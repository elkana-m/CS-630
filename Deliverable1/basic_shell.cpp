// basic_shell.cpp - A basic Unix-like shell for an OS class project.
// Demonstrates fork(), execvp(), waitpid(), and simple job control.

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
// Built-in command helpers
// ---------------------------------------------------------------------------

static bool is_builtin(const std::string& cmd) {
    static const std::vector<std::string> builtins = {
        "cd", "pwd", "exit", "echo", "clear", "ls", "cat",
        "mkdir", "rmdir", "rm", "touch", "kill", "jobs", "fg", "bg"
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
