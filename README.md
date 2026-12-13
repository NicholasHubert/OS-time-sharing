# Time-Sharing Simulation with Signals and Timers

**English** | [Bahasa Indonesia](README.id.md)

AOL case study for **COMP6697001 Operating Systems** (2026-2027, semester 1).

This C program simulates a **time-sharing system** using **Round Robin** scheduling on Linux. Each task is a real child process. The parent process acts as the scheduler and drives it only with **POSIX signals** and an **interval timer**:

| OS concept | How the program does it |
| --- | --- |
| Timer interrupt | `setitimer()` sends `SIGALRM` every 1 second (1 tick = 1 time unit) |
| Scheduler | `on_tick()`, the `SIGALRM` handler |
| Dispatch a process | `kill(pid, SIGCONT)` |
| Preempt a process | `kill(pid, SIGSTOP)` |
| Process finished | `kill(pid, SIGKILL)` + `waitpid()` |

## Requirements

- Linux or another UNIX (the program uses `fork()`, `SIGSTOP`/`SIGCONT` and `setitimer()`, so it does **not** run on Windows; use a Linux VM, WSL 2 or dual boot)
- GCC

```bash
sudo apt update
sudo apt install -y build-essential
gcc --version
```

## Build and run

```bash
git clone https://github.com/NicholasHubert/OS-time-sharing
cd OS-time-sharing
gcc -Wall -o time_sharing_signals time_sharing_signals.c
./time_sharing_signals
```

The run takes about 11 seconds with the default workload. Press `Ctrl+C` to stop early; all child processes are killed and cleaned up.

## Configuration

Edit the block marked `EDIT HERE` in `time_sharing_signals.c` and recompile:

```c
Process p[] = {
    { .id = 1, .at = 0, .bt = 5 },   /* id, arrival time, burst time */
    { .id = 2, .at = 1, .bt = 3 },
    { .id = 3, .at = 2, .bt = 1 },
    { .id = 4, .at = 3, .bt = 2 },
};
int quantum = 2;
```

Keep the total burst time under 100 ticks, because the ready queue and Gantt arrays have 100 slots.

## Sample output

Scheduler lines for the default workload (the `P<id> working (PID ...)` lines printed by the children are left out; PIDs differ on every run):

```text
t=0  SIGCONT -> P1 runs
t=2  SIGSTOP -> P1 preempted
t=2  SIGCONT -> P2 runs
t=4  SIGSTOP -> P2 preempted
t=4  SIGCONT -> P3 runs
t=5  SIGKILL -> P3 finished
t=5  SIGCONT -> P1 runs
t=7  SIGSTOP -> P1 preempted
t=7  SIGCONT -> P4 runs
t=9  SIGKILL -> P4 finished
t=9  SIGCONT -> P2 runs
t=10 SIGKILL -> P2 finished
t=10 SIGCONT -> P1 runs
t=11 SIGKILL -> P1 finished

Gantt Chart:
0 [P1] 2 [P2] 4 [P3] 5 [P1] 7 [P4] 9 [P2] 10 [P1] 11

PID	AT	BT	CT	TAT	WT
P1	0	5	11	11	6
P2	1	3	10	9	6
P3	2	1	5	3	2
P4	3	2	9	6	4
```

AT = arrival time, BT = burst time, CT = completion time, TAT = turnaround time (CT − AT), WT = waiting time (TAT − BT). Average TAT = 7.25, average WT = 4.5.

## Watching the processes

While the program runs, open a second terminal:

```bash
watch -n 0.5 'ps -eo pid,ppid,stat,cmd | grep [t]ime_sharing'
```

Children waiting in the ready queue show state `T` (stopped); the running child shows `S` or `R`.

## Repository contents

| File | Description |
| --- | --- |
| `time_sharing_signals.c` | Source code |
| `README.md` / `README.id.md` | This file (English / Bahasa Indonesia) |
| `DOCUMENTATION.md` / `DOCUMENTATION.id.md` | Detailed explanation of the design and the code (English / Bahasa Indonesia) |
