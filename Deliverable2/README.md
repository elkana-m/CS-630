# Basic Unix-like Shell

A simple command-line shell written in C++ for an operating systems course project. It supports built-in commands, external programs via `fork()`/`execvp()`, foreground and background execution, basic job control, and CPU scheduling simulation (Round-Robin, priority, and preemptive priority).

## Prerequisites

- C++17 compiler (`g++` or `clang++`)
- Unix-like system (Linux or macOS)

## Build

Using Make:

```bash
make build
```

Or compile directly:

```bash
g++ -std=c++17 basic_shell.cpp -o basic_shell
```

## Run

```bash
make run
```

Or:

```bash
./basic_shell
```

## Clean

```bash
make clean
```

## Example Commands

```
pwd
echo hello world
ls
cat file.txt
mkdir test
touch test.txt
rm test.txt
sleep 10 &
jobs
fg 1
bg 1
kill 12345
exit
```

## Built-in Commands

| Command | Description |
|---------|-------------|
| `cd [dir]` | Change directory |
| `pwd` | Print working directory |
| `exit` | Exit the shell |
| `echo [text]` | Print text |
| `clear` | Clear the screen |
| `ls [dir]` | List directory contents |
| `cat [file]` | Display file contents |
| `mkdir [dir]` | Create a directory |
| `rmdir [dir]` | Remove an empty directory |
| `rm [file]` | Remove a file |
| `touch [file]` | Create or update a file |
| `kill [pid]` | Send SIGTERM to a process |
| `jobs` | List background jobs |
| `fg [job_id]` | Bring a job to the foreground |
| `bg [job_id]` | Resume a stopped background job |

Append `&` to any external command to run it in the background (e.g. `sleep 5 &`).

## Process Scheduling Simulation

The shell includes a simulated CPU scheduler for demonstrating OS scheduling algorithms. Each burst-time unit equals 100 ms of wall-clock time.

**Priority convention:** lower numbers mean higher priority (1 = highest). When priorities tie, FCFS order (by `addproc` sequence) breaks the tie.

| Command | Description |
|---------|-------------|
| `addproc <name> <burst_time> <priority>` | Add a simulated process |
| `procs` | List all simulated processes |
| `clearprocs` | Remove all simulated processes |
| `runrr <quantum>` | Run Round-Robin scheduling with the given time quantum |
| `runpriority` | Run non-preemptive priority scheduling (highest priority first) |
| `runprioritylive [interval]` | Run preemptive priority scheduling with staggered arrivals |

### Round-Robin Example

```
addproc A 4 2
addproc B 3 1
runrr 2
```

Each process runs for at most 2 time units per turn. Processes with remaining work return to the back of the ready queue.

### Priority Scheduling Example

```
addproc worker 5 5
addproc urgent 3 1
runpriority
```

Processes run to completion in priority order (urgent first, then worker).

### Preemption Demo

Add a lower-priority process first, then a higher-priority one. `runprioritylive` staggers arrivals so the second process can preempt the first:

```
addproc low 4 5
addproc high 2 1
runprioritylive 2
```

At t=0, `low` starts running. At t=2, `high` arrives and preempts `low` because priority 1 beats priority 5. After `high` completes, `low` resumes.
