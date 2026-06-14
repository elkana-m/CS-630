# Basic Unix-like Shell

A C++17 command-line shell for an operating systems course project. It combines a working Unix-like shell with three internal OS simulations:

- **Shell** — built-in commands, external programs via `fork()`/`execvp()`, foreground/background jobs, and job control
- **CPU scheduling** — Round-Robin, non-preemptive priority, and preemptive priority
- **Memory management** — paging, page faults, and FIFO/LRU page replacement
- **Process synchronization** — producer-consumer demo using mutexes and condition variables

## Prerequisites

- C++17 compiler (`g++` or `clang++`)
- Unix-like system (Linux or macOS)

## Quick Start

```bash
make run
```

This builds the shell (if needed) and starts it. You should see the `myshell>` prompt.

## Build, Run, and Clean

| Target | Command | Description |
|--------|---------|-------------|
| Build | `make` or `make build` | Compile `basic_shell.cpp` |
| Run | `make run` | Build and launch the shell |
| Clean | `make clean` | Remove the compiled binary |

Compile manually:

```bash
g++ -std=c++17 -Wall -Wextra -pedantic basic_shell.cpp -o basic_shell
./basic_shell
```

## Shell Commands

### Built-in Commands

| Command | Description |
|---------|-------------|
| `cd [dir]` | Change directory (defaults to `$HOME`) |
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

### External Commands and Job Control

Any command not listed above is executed as an external program. Append `&` to run it in the background:

```
sleep 10 &
jobs
fg 1
bg 1
```

Built-in commands cannot run in the background.

---

## CPU Scheduling Simulation

Simulates process scheduling without affecting real OS processes. Each burst-time unit equals 100 ms of wall-clock time.

**Priority convention:** lower numbers mean higher priority (1 = highest). Ties are broken by FCFS order (the sequence processes were added with `addproc`).

| Command | Description |
|---------|-------------|
| `addproc <name> <burst_time> <priority>` | Add a simulated process |
| `procs` | List all simulated processes |
| `clearprocs` | Remove all simulated processes |
| `runrr <quantum>` | Round-Robin scheduling with the given time quantum |
| `runpriority` | Non-preemptive priority scheduling |
| `runprioritylive [interval]` | Preemptive priority scheduling with staggered arrivals |

### Round-Robin

```
addproc A 4 2
addproc B 3 1
runrr 2
```

Each process runs for at most 2 time units per turn. Processes with remaining work return to the back of the ready queue.

### Non-Preemptive Priority

```
addproc worker 5 5
addproc urgent 3 1
runpriority
```

Processes run to completion in priority order (`urgent` first, then `worker`).

### Preemptive Priority

```
addproc low 4 5
addproc high 2 1
runprioritylive 2
```

At t=0, `low` starts running. At t=2, `high` arrives and preempts `low` because priority 1 beats priority 5. After `high` completes, `low` resumes.

---

## Memory Management Simulation

Simulates paging and page replacement in a fixed number of physical frames. This is separate from real OS memory — it models textbook paging behavior for demonstration.

| Command | Description |
|---------|-------------|
| `meminit <frames> <frame_size>` | Initialize simulated physical memory |
| `memalgo <fifo\|lru>` | Select page replacement algorithm |
| `memaccess <process_id> <page_number>` | Simulate a page access (hit or fault) |
| `memfree <process_id>` | Free all pages belonging to a process |
| `memstatus` | Print the frame table and statistics |
| `memreset` | Clear all frames and reset the page fault count |

Memory commands require `meminit` first. `memreset` clears frame contents but keeps the initialized frame count and size.

### FIFO Example

```
meminit 3 4
memalgo fifo
memaccess 1 0
memaccess 1 1
memaccess 2 0
memaccess 3 0
memstatus
```

When memory is full, FIFO replaces the page that was loaded earliest.

### LRU Example

```
meminit 3 4
memalgo lru
memaccess 1 0
memaccess 1 1
memaccess 2 0
memaccess 1 0
memaccess 3 0
```

Re-accessing process 1 page 0 marks it as recently used, so LRU evicts process 1 page 1 instead when memory is full.

---

## Process Synchronization Simulation

Demonstrates the producer-consumer problem using a bounded buffer protected by a `std::mutex` and `std::condition_variable`. Producers and consumers run in separate threads concurrently.

| Command | Description |
|---------|-------------|
| `syncdemo` | Run with defaults (2 producers, 2 consumers, buffer size 5, 5 items each) |
| `syncdemo <producers> <consumers> <buffer_capacity> <items_per_producer>` | Run with custom settings |
| `syncunsafe` | Compare an unprotected shared counter vs a mutex-protected counter |

All threads are joined before the shell prompt returns. The demo prints waiting, produce, and consume events, then a summary of totals.

### Default Demo

```
syncdemo
```

### Custom Demo

```
syncdemo 2 2 5 5
```

All four arguments must be positive integers.

---

## Project Files

| File | Description |
|------|-------------|
| `basic_shell.cpp` | Shell implementation and all simulation modules |
| `Makefile` | Build, run, and clean targets |
