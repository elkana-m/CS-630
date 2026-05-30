// basic_shell.cpp - A basic Unix-like shell for an OS class project.
// Demonstrates fork(), execvp(), waitpid(), simple job control, and
// CPU scheduling simulation (Round-Robin, priority, and preemption).

#include <iostream>
#include <string>
#include <vector>
#include <sstream>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <sys/wait.h>
#include <signal.h>
#include <queue>
#include <deque>
#include <thread>
#include <chrono>
#include <iomanip>

namespace fs = std::filesystem;

// ---------------------------------------------------------------------------
// Job tracking for background process management
// ---------------------------------------------------------------------------

enum class JobStatus { Running, Stopped, Done };

struct Job {
    int job_id;
    pid_t pid;
    std::string command;
    JobStatus status;
};

static std::vector<Job> g_jobs;
static int g_next_job_id = 1;

static const char* status_to_string(JobStatus s) {
    switch (s) {
        case JobStatus::Running: return "Running";
        case JobStatus::Stopped: return "Stopped";
        case JobStatus::Done:    return "Done";
    }
    return "Unknown";
}

static void trim(std::string& s) {
    auto not_space = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), not_space));
    s.erase(std::find_if(s.rbegin(), s.rend(), not_space).base(), s.end());
}

static std::vector<std::string> tokenize(const std::string& line) {
    std::vector<std::string> tokens;
    std::istringstream iss(line);
    std::string tok;
    while (iss >> tok) {
        tokens.push_back(tok);
    }
    return tokens;
}

static Job* find_job_by_id(int job_id) {
    for (auto& j : g_jobs) {
        if (j.job_id == job_id) return &j;
    }
    return nullptr;
}

static void remove_job_by_id(int job_id) {
    g_jobs.erase(
        std::remove_if(g_jobs.begin(), g_jobs.end(),
                       [job_id](const Job& j) { return j.job_id == job_id; }),
        g_jobs.end());
}

static void add_job(pid_t pid, const std::string& command) {
    g_jobs.push_back({g_next_job_id++, pid, command, JobStatus::Running});
}

// Reap background jobs using waitpid() with WNOHANG (non-blocking).
static void reap_background_jobs() {
    for (auto it = g_jobs.begin(); it != g_jobs.end(); ) {
        if (it->status == JobStatus::Done) {
            it = g_jobs.erase(it);
            continue;
        }

        int status = 0;
        pid_t result = waitpid(it->pid, &status, WNOHANG | WUNTRACED);

        if (result == 0) {
            // Child still running
            ++it;
        } else if (result == it->pid) {
            if (WIFSTOPPED(status)) {
                it->status = JobStatus::Stopped;
                ++it;
            } else if (WIFEXITED(status) || WIFSIGNALED(status)) {
                it = g_jobs.erase(it);
            } else {
                ++it;
            }
        } else if (result < 0) {
            // Process no longer exists
            it = g_jobs.erase(it);
        } else {
            ++it;
        }
    }
}

// ---------------------------------------------------------------------------
// Simulated process scheduling (Round-Robin, priority, preemption)
// ---------------------------------------------------------------------------

enum class ProcStatus { Waiting, Running, Completed };

struct SimProcess {
    int process_id;
    std::string name;
    int burst_time;
    int remaining_time;
    int priority;       // Lower number = higher priority (Unix-style)
    int arrival_order;  // FCFS tiebreaker when priorities are equal
    ProcStatus status;
};

static std::vector<SimProcess> g_sim_procs;
static int g_next_process_id = 1;
static int g_next_arrival_order = 1;

// One simulated CPU tick maps to this wall-clock duration for visibility.
static constexpr auto kSimTick = std::chrono::milliseconds(100);

static const char* proc_status_to_string(ProcStatus s) {
    switch (s) {
        case ProcStatus::Waiting:   return "Waiting";
        case ProcStatus::Running:   return "Running";
        case ProcStatus::Completed: return "Completed";
    }
    return "Unknown";
}

// Parse a positive integer from a token; returns -1 on failure.
static int parse_positive_int(const std::string& token, const char* field_name) {
    try {
        size_t pos = 0;
        long value = std::stol(token, &pos);
        if (pos != token.size() || value <= 0) {
            std::cerr << field_name << ": must be a positive integer\n";
            return -1;
        }
        if (value > 100000) {
            std::cerr << field_name << ": value too large\n";
            return -1;
        }
        return static_cast<int>(value);
    } catch (...) {
        std::cerr << field_name << ": invalid integer '" << token << "'\n";
        return -1;
    }
}

// Priority queue comparator: lowest priority number (highest importance) first,
// then earliest arrival_order (FCFS) when priorities tie.
struct PriorityCompare {
    bool operator()(const SimProcess* a, const SimProcess* b) const {
        if (a->priority != b->priority) {
            return a->priority > b->priority;
        }
        return a->arrival_order > b->arrival_order;
    }
};

static void reset_sim_procs_for_run() {
    for (auto& p : g_sim_procs) {
        p.remaining_time = p.burst_time;
        p.status = ProcStatus::Waiting;
    }
}

static int builtin_addproc(const std::vector<std::string>& args) {
    if (args.size() != 4) {
        std::cerr << "addproc: usage: addproc <name> <burst_time> <priority>\n";
        return 1;
    }

    const std::string& name = args[1];
    if (name.empty()) {
        std::cerr << "addproc: process name cannot be empty\n";
        return 1;
    }

    int burst = parse_positive_int(args[2], "addproc: burst_time");
    if (burst < 0) return 1;

    int priority = parse_positive_int(args[3], "addproc: priority");
    if (priority < 0) return 1;
    if (priority > 99) {
        std::cerr << "addproc: priority must be between 1 and 99\n";
        return 1;
    }

    g_sim_procs.push_back({
        g_next_process_id++,
        name,
        burst,
        burst,
        priority,
        g_next_arrival_order++,
        ProcStatus::Waiting
    });

    std::cout << "Added process " << name << " (PID " << g_sim_procs.back().process_id
              << ", burst " << burst << ", priority " << priority << ")\n";
    return 0;
}

static int builtin_procs(const std::vector<std::string>& /*args*/) {
    if (g_sim_procs.empty()) {
        std::cout << "No simulated processes.\n";
        return 0;
    }

    std::cout << std::left
              << std::setw(5)  << "PID"
              << std::setw(12) << "NAME"
              << std::setw(8)  << "BURST"
              << std::setw(10) << "REMAIN"
              << std::setw(10) << "PRIORITY"
              << std::setw(8)  << "ORDER"
              << std::setw(12) << "STATUS"
              << '\n';

    for (const auto& p : g_sim_procs) {
        std::cout << std::left
                  << std::setw(5)  << p.process_id
                  << std::setw(12) << p.name
                  << std::setw(8)  << p.burst_time
                  << std::setw(10) << p.remaining_time
                  << std::setw(10) << p.priority
                  << std::setw(8)  << p.arrival_order
                  << std::setw(12) << proc_status_to_string(p.status)
                  << '\n';
    }
    return 0;
}

static int builtin_clearprocs(const std::vector<std::string>& /*args*/) {
    g_sim_procs.clear();
    g_next_process_id = 1;
    g_next_arrival_order = 1;
    std::cout << "Cleared all simulated processes.\n";
    return 0;
}

// Round-Robin scheduling: each process receives at most <quantum> ticks per turn.
// Processes with remaining work rejoin the tail of the ready queue (FIFO).
static int builtin_runrr(const std::vector<std::string>& args) {
    if (args.size() != 2) {
        std::cerr << "runrr: usage: runrr <quantum>\n";
        return 1;
    }

    int quantum = parse_positive_int(args[1], "runrr: quantum");
    if (quantum < 0) return 1;

    if (g_sim_procs.empty()) {
        std::cerr << "runrr: no processes to schedule\n";
        return 1;
    }

    reset_sim_procs_for_run();

    std::deque<SimProcess*> ready;
    for (auto& p : g_sim_procs) {
        ready.push_back(&p);
    }

    std::cout << "=== Round-Robin scheduling (quantum=" << quantum << ") ===\n";

    int tick = 0;
    while (!ready.empty()) {
        SimProcess* current = ready.front();
        ready.pop_front();

        int slice = std::min(quantum, current->remaining_time);
        current->status = ProcStatus::Running;

        std::cout << "[tick " << tick << "] Running " << current->name
                  << " (PID " << current->process_id << ") for " << slice
                  << " unit(s), remaining before=" << current->remaining_time << '\n';

        std::this_thread::sleep_for(kSimTick * slice);
        current->remaining_time -= slice;
        tick += slice;

        if (current->remaining_time > 0) {
            current->status = ProcStatus::Waiting;
            std::cout << "[tick " << tick << "] " << current->name
                      << " (PID " << current->process_id << ") preempted, "
                      << "remaining=" << current->remaining_time
                      << " -> back of queue\n";
            ready.push_back(current);
        } else {
            current->status = ProcStatus::Completed;
            std::cout << "[tick " << tick << "] COMPLETED " << current->name
                      << " (PID " << current->process_id << ")\n";
        }
    }

    std::cout << "=== Round-Robin finished at tick " << tick << " ===\n";
    return 0;
}

// Non-preemptive priority scheduling: always run the highest-priority ready
// process to completion. Equal priorities use FCFS (arrival_order).
static int builtin_runpriority(const std::vector<std::string>& args) {
    if (args.size() != 1) {
        std::cerr << "runpriority: usage: runpriority\n";
        return 1;
    }

    if (g_sim_procs.empty()) {
        std::cerr << "runpriority: no processes to schedule\n";
        return 1;
    }

    reset_sim_procs_for_run();

    std::priority_queue<SimProcess*, std::vector<SimProcess*>, PriorityCompare> ready;
    for (auto& p : g_sim_procs) {
        ready.push(&p);
    }

    std::cout << "=== Priority scheduling (non-preemptive) ===\n";

    int tick = 0;
    while (!ready.empty()) {
        SimProcess* current = ready.top();
        ready.pop();
        current->status = ProcStatus::Running;

        std::cout << "[tick " << tick << "] Running " << current->name
                  << " (PID " << current->process_id << ", priority "
                  << current->priority << ") for " << current->remaining_time
                  << " unit(s)\n";

        std::this_thread::sleep_for(kSimTick * current->remaining_time);
        tick += current->remaining_time;
        current->remaining_time = 0;
        current->status = ProcStatus::Completed;

        std::cout << "[tick " << tick << "] COMPLETED " << current->name
                  << " (PID " << current->process_id << ")\n";
    }

    std::cout << "=== Priority scheduling finished at tick " << tick << " ===\n";
    return 0;
}

// Returns true if process a has strictly higher priority than b (lower number wins).
static bool has_higher_priority(const SimProcess* a, const SimProcess* b) {
    if (a->priority != b->priority) {
        return a->priority < b->priority;
    }
    return a->arrival_order < b->arrival_order;
}

// Preemptive priority scheduling with staggered arrivals: process i (by arrival_order)
// arrives at time i * arrival_interval. If a higher-priority process arrives while a
// lower-priority process is running, the running process is preempted and re-queued.
static int builtin_runprioritylive(const std::vector<std::string>& args) {
    if (args.size() > 2) {
        std::cerr << "runprioritylive: usage: runprioritylive [arrival_interval]\n";
        return 1;
    }

    int arrival_interval = 2;
    if (args.size() == 2) {
        arrival_interval = parse_positive_int(args[1], "runprioritylive: arrival_interval");
        if (arrival_interval < 0) return 1;
    }

    if (g_sim_procs.empty()) {
        std::cerr << "runprioritylive: no processes to schedule\n";
        return 1;
    }

    reset_sim_procs_for_run();

    // Work on a sorted copy; assign synthetic arrival times by FCFS order.
    std::vector<SimProcess> work = g_sim_procs;
    std::sort(work.begin(), work.end(),
              [](const SimProcess& a, const SimProcess& b) {
                  return a.arrival_order < b.arrival_order;
              });

    std::vector<int> arrival_times(work.size());
    for (size_t i = 0; i < work.size(); ++i) {
        arrival_times[i] = static_cast<int>(i) * arrival_interval;
    }

    std::priority_queue<SimProcess*, std::vector<SimProcess*>, PriorityCompare> ready;
    SimProcess* running = nullptr;
    int running_remaining = 0;
    int clock = 0;
    size_t next_idx = 0;

    std::cout << "=== Preemptive priority scheduling (arrival_interval="
              << arrival_interval << ") ===\n";

    while (running || !ready.empty() || next_idx < work.size()) {
        while (next_idx < work.size() && arrival_times[next_idx] <= clock) {
            SimProcess* arrived = &work[next_idx];
            arrived->status = ProcStatus::Waiting;
            ready.push(arrived);

            std::cout << "[t=" << clock << "] ARRIVED " << arrived->name
                      << " (PID " << arrived->process_id << ", priority "
                      << arrived->priority << ", burst " << arrived->burst_time << ")\n";

            if (running && has_higher_priority(arrived, running)) {
                std::cout << "[t=" << clock << "] PREEMPT " << running->name
                          << " (PID " << running->process_id << ", priority "
                          << running->priority << ") -> higher priority "
                          << arrived->name << " (priority " << arrived->priority
                          << ") takes CPU\n";
                running->remaining_time = running_remaining;
                running->status = ProcStatus::Waiting;
                ready.push(running);
                running = nullptr;
                running_remaining = 0;
            }

            ++next_idx;
        }

        if (!running && !ready.empty()) {
            running = ready.top();
            ready.pop();
            running_remaining = running->remaining_time;
            running->status = ProcStatus::Running;

            std::cout << "[t=" << clock << "] SCHEDULE " << running->name
                      << " (PID " << running->process_id << ", priority "
                      << running->priority << ", remaining " << running_remaining
                      << ")\n";
        }

        if (!running) {
            if (next_idx < work.size()) {
                clock = arrival_times[next_idx];
                continue;
            }
            break;
        }

        std::this_thread::sleep_for(kSimTick);
        --running_remaining;
        ++clock;

        if (running_remaining <= 0) {
            running->remaining_time = 0;
            running->status = ProcStatus::Completed;
            std::cout << "[t=" << clock << "] COMPLETED " << running->name
                      << " (PID " << running->process_id << ")\n";
            running = nullptr;
        }
    }

    // Sync completion state back to the global process list.
    for (const auto& w : work) {
        for (auto& p : g_sim_procs) {
            if (p.process_id == w.process_id) {
                p.remaining_time = w.remaining_time;
                p.status = w.status;
                break;
            }
        }
    }

    std::cout << "=== Preemptive priority scheduling finished at t=" << clock << " ===\n";
    return 0;
}

// ---------------------------------------------------------------------------
// Built-in command helpers
// ---------------------------------------------------------------------------

static bool is_builtin(const std::string& cmd) {
    static const std::vector<std::string> builtins = {
        "cd", "pwd", "exit", "echo", "clear", "ls", "cat",
        "mkdir", "rmdir", "rm", "touch", "kill", "jobs", "fg", "bg",
        "addproc", "procs", "clearprocs", "runrr", "runpriority", "runprioritylive"
    };
    return std::find(builtins.begin(), builtins.end(), cmd) != builtins.end();
}

static int builtin_cd(const std::vector<std::string>& args) {
    const char* dir = nullptr;
    if (args.size() < 2) {
        dir = getenv("HOME");
        if (!dir) {
            std::cerr << "cd: HOME not set\n";
            return 1;
        }
    } else {
        dir = args[1].c_str();
    }
    if (chdir(dir) != 0) {
        perror("cd");
        return 1;
    }
    return 0;
}

static int builtin_pwd(const std::vector<std::string>& /*args*/) {
    char buf[4096];
    if (getcwd(buf, sizeof(buf)) == nullptr) {
        perror("pwd");
        return 1;
    }
    std::cout << buf << '\n';
    return 0;
}

static int builtin_echo(const std::vector<std::string>& args) {
    for (size_t i = 1; i < args.size(); ++i) {
        if (i > 1) std::cout << ' ';
        std::cout << args[i];
    }
    std::cout << '\n';
    return 0;
}

static int builtin_clear(const std::vector<std::string>& /*args*/) {
    std::cout << "\033[2J\033[H";
    return 0;
}

static int builtin_ls(const std::vector<std::string>& args) {
    fs::path dir = (args.size() >= 2) ? args[1] : ".";
    std::error_code ec;
    if (!fs::exists(dir, ec)) {
        std::cerr << "ls: cannot access '" << dir.string() << "': No such file or directory\n";
        return 1;
    }
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (ec) break;
        std::cout << entry.path().filename().string() << '\n';
    }
    if (ec) {
        std::cerr << "ls: " << ec.message() << '\n';
        return 1;
    }
    return 0;
}

static int builtin_cat(const std::vector<std::string>& args) {
    if (args.size() < 2) {
        std::cerr << "cat: missing file operand\n";
        return 1;
    }
    std::ifstream in(args[1]);
    if (!in) {
        std::cerr << "cat: cannot open '" << args[1] << "'\n";
        return 1;
    }
    std::string line;
    while (std::getline(in, line)) {
        std::cout << line << '\n';
    }
    return 0;
}

static int builtin_mkdir(const std::vector<std::string>& args) {
    if (args.size() < 2) {
        std::cerr << "mkdir: missing operand\n";
        return 1;
    }
    std::error_code ec;
    if (!fs::create_directory(args[1], ec)) {
        std::cerr << "mkdir: cannot create directory '" << args[1] << "': "
                  << ec.message() << '\n';
        return 1;
    }
    return 0;
}

static int builtin_rmdir(const std::vector<std::string>& args) {
    if (args.size() < 2) {
        std::cerr << "rmdir: missing operand\n";
        return 1;
    }
    std::error_code ec;
    if (!fs::remove(args[1], ec) || ec) {
        std::cerr << "rmdir: cannot remove '" << args[1] << "': "
                  << (ec ? ec.message() : "directory not empty or does not exist") << '\n';
        return 1;
    }
    return 0;
}

static int builtin_rm(const std::vector<std::string>& args) {
    if (args.size() < 2) {
        std::cerr << "rm: missing operand\n";
        return 1;
    }
    std::error_code ec;
    if (!fs::remove(args[1], ec)) {
        std::cerr << "rm: cannot remove '" << args[1] << "': "
                  << ec.message() << '\n';
        return 1;
    }
    return 0;
}

static int builtin_touch(const std::vector<std::string>& args) {
    if (args.size() < 2) {
        std::cerr << "touch: missing file operand\n";
        return 1;
    }
    std::error_code ec;
    if (fs::exists(args[1], ec)) {
        fs::last_write_time(args[1], fs::file_time_type::clock::now(), ec);
    } else {
        std::ofstream out(args[1]);
        if (!out) {
            std::cerr << "touch: cannot create '" << args[1] << "'\n";
            return 1;
        }
    }
    if (ec) {
        std::cerr << "touch: " << ec.message() << '\n';
        return 1;
    }
    return 0;
}

static int builtin_kill(const std::vector<std::string>& args) {
    if (args.size() < 2) {
        std::cerr << "kill: missing operand\n";
        return 1;
    }
    pid_t pid = 0;
    try {
        pid = static_cast<pid_t>(std::stol(args[1]));
    } catch (...) {
        std::cerr << "kill: invalid pid '" << args[1] << "'\n";
        return 1;
    }
    if (pid <= 0) {
        std::cerr << "kill: invalid pid\n";
        return 1;
    }
    if (::kill(pid, SIGTERM) != 0) {
        perror("kill");
        return 1;
    }
    return 0;
}

static int builtin_jobs(const std::vector<std::string>& /*args*/) {
    for (const auto& j : g_jobs) {
        if (j.status == JobStatus::Done) continue;
        std::cout << '[' << j.job_id << "] " << j.pid << ' '
                  << status_to_string(j.status) << ' ' << j.command << '\n';
    }
    return 0;
}

// Job control: bring a background job to the foreground and wait for it.
static int builtin_fg(const std::vector<std::string>& args) {
    if (args.size() < 2) {
        std::cerr << "fg: job id required\n";
        return 1;
    }
    int job_id = 0;
    try {
        job_id = std::stoi(args[1]);
    } catch (...) {
        std::cerr << "fg: invalid job id '" << args[1] << "'\n";
        return 1;
    }

    Job* job = find_job_by_id(job_id);
    if (!job) {
        std::cerr << "fg: job " << job_id << " not found\n";
        return 1;
    }

    // Job control: resume stopped job with SIGCONT before waiting
    if (job->status == JobStatus::Stopped) {
        if (kill(job->pid, SIGCONT) != 0) {
            perror("fg");
            return 1;
        }
        job->status = JobStatus::Running;
    }

    // Foreground: block until the child exits or stops (waitpid)
    int status = 0;
    pid_t result = waitpid(job->pid, &status, WUNTRACED);

    if (result < 0) {
        perror("fg");
        remove_job_by_id(job_id);
        return 1;
    }

    if (WIFSTOPPED(status)) {
        job->status = JobStatus::Stopped;
    } else {
        remove_job_by_id(job_id);
    }
    return 0;
}

// Job control: resume a stopped background job
static int builtin_bg(const std::vector<std::string>& args) {
    if (args.size() < 2) {
        std::cerr << "bg: job id required\n";
        return 1;
    }
    int job_id = 0;
    try {
        job_id = std::stoi(args[1]);
    } catch (...) {
        std::cerr << "bg: invalid job id '" << args[1] << "'\n";
        return 1;
    }

    Job* job = find_job_by_id(job_id);
    if (!job) {
        std::cerr << "bg: job " << job_id << " not found\n";
        return 1;
    }

    if (job->status == JobStatus::Running) {
        std::cerr << "bg: job " << job_id << " is already running\n";
        return 1;
    }

    // Job control: send SIGCONT to resume the stopped process
    if (kill(job->pid, SIGCONT) != 0) {
        perror("bg");
        return 1;
    }
    job->status = JobStatus::Running;
    std::cout << '[' << job->job_id << "] " << job->pid << ' '
              << status_to_string(job->status) << ' ' << job->command << '\n';
    return 0;
}

// Returns -1 for exit, otherwise shell command exit status
static int run_builtin(const std::vector<std::string>& args) {
    const std::string& cmd = args[0];

    if (cmd == "exit") return -1;
    if (cmd == "cd")    return builtin_cd(args);
    if (cmd == "pwd")   return builtin_pwd(args);
    if (cmd == "echo")  return builtin_echo(args);
    if (cmd == "clear") return builtin_clear(args);
    if (cmd == "ls")    return builtin_ls(args);
    if (cmd == "cat")   return builtin_cat(args);
    if (cmd == "mkdir") return builtin_mkdir(args);
    if (cmd == "rmdir") return builtin_rmdir(args);
    if (cmd == "rm")    return builtin_rm(args);
    if (cmd == "touch") return builtin_touch(args);
    if (cmd == "kill")  return builtin_kill(args);
    if (cmd == "jobs")  return builtin_jobs(args);
    if (cmd == "fg")    return builtin_fg(args);
    if (cmd == "bg")    return builtin_bg(args);

    if (cmd == "addproc")         return builtin_addproc(args);
    if (cmd == "procs")           return builtin_procs(args);
    if (cmd == "clearprocs")      return builtin_clearprocs(args);
    if (cmd == "runrr")           return builtin_runrr(args);
    if (cmd == "runpriority")     return builtin_runpriority(args);
    if (cmd == "runprioritylive") return builtin_runprioritylive(args);

    return 1;
}

// ---------------------------------------------------------------------------
// External command execution: fork(), execvp(), waitpid()
// ---------------------------------------------------------------------------

static void execute_external(const std::vector<std::string>& args,
                             bool background,
                             const std::string& original_line) {
    if (args.empty()) return;

    // fork() creates a child process
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        // Child process: replace image with execvp()
        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        for (auto& arg : args) {
            argv.push_back(const_cast<char*>(arg.c_str()));
        }
        argv.push_back(nullptr);

        execvp(args[0].c_str(), argv.data());
        // execvp only returns on failure
        std::cerr << args[0] << ": command not found\n";
        _exit(127);
    }

    // Parent process
    if (background) {
        // Background: track job and return to prompt immediately
        add_job(pid, original_line);
    } else {
        // Foreground: waitpid() blocks until child finishes
        int status = 0;
        if (waitpid(pid, &status, 0) < 0) {
            perror("waitpid");
        }
    }
}

static void parse_and_execute(const std::string& line) {
    std::string trimmed = line;
    trim(trimmed);
    if (trimmed.empty()) return;

    std::vector<std::string> args = tokenize(trimmed);
    if (args.empty()) return;

    bool background = false;
    if (args.back() == "&") {
        background = true;
        args.pop_back();
        if (args.empty()) {
            std::cerr << "syntax error: empty command before '&'\n";
            return;
        }
    }

    std::string cmd_line;
    for (size_t i = 0; i < args.size(); ++i) {
        if (i > 0) cmd_line += ' ';
        cmd_line += args[i];
    }

    if (is_builtin(args[0])) {
        if (background) {
            std::cerr << args[0] << ": cannot run built-in in background\n";
            return;
        }
        int rc = run_builtin(args);
        if (rc == -1) exit(0);
    } else {
        execute_external(args, background, cmd_line);
    }
}

// ---------------------------------------------------------------------------
// Main shell loop
// ---------------------------------------------------------------------------

int main() {
    // Optional: avoid SIGTTOU/SIGTTIN stopping the shell during job control
    signal(SIGTTOU, SIG_IGN);
    signal(SIGTTIN, SIG_IGN);

    std::string line;
    while (true) {
        reap_background_jobs();

        std::cout << "myshell> " << std::flush;

        if (!std::getline(std::cin, line)) {
            std::cout << '\n';
            break;
        }

        parse_and_execute(line);
    }

    return 0;
}
