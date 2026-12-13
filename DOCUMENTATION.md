# Technical Documentation: Time-Sharing Simulation

**English** | [Bahasa Indonesia](DOCUMENTATION.id.md)

This document explains how `time_sharing_signals.c` works, at the level needed to present it in the demo video and to modify it. See [README.md](README.md) for how to build and run it.

## 1. Concept

A time-sharing OS gives each process a short **time quantum** on the CPU in turn. A hardware **timer interrupt** gives control back to the kernel. The kernel's **scheduler** then decides whether to keep the current process or to **preempt** it and **dispatch** the next one from the **ready queue**.

The program reproduces this in user space:

```
            +-------------------------------+
            |  Kernel: ITIMER_REAL timer    |
            +---------------+---------------+
                            | SIGALRM every 1 s  (= timer interrupt)
                            v
+-----------------------------------------------------------+
|  Parent process  (= kernel scheduler)                     |
|  on_tick(): charge tick -> admit -> finish? -> preempt?   |
|             -> dispatch                                   |
+------+--------------------+--------------------+----------+
       | SIGCONT            | SIGSTOP            | SIGKILL
       v                    v                    v
   +--------+          +--------+           +--------+
   |  P1    |          |  P2    |    ...    |  Pn    |   child processes
   | (fork) |          | (fork) |           | (fork) |   (= user tasks)
   +--------+          +--------+           +--------+
```

| OS concept | In the program | Where |
| --- | --- | --- |
| Timer interrupt | `setitimer(ITIMER_REAL)` → `SIGALRM` every 1 s | line 143 |
| Interrupt handler / scheduler | `on_tick()` | lines 68–98 |
| Process creation | `fork()` | line 118 |
| Ready queue | `queue[]`, `front`, `rear` (FIFO) | line 37 |
| Dispatch | `kill(pid, SIGCONT)` in `dispatch()` | line 63 |
| Preemption | `kill(pid, SIGSTOP)` | line 90 |
| Termination | `kill(pid, SIGKILL)` + `waitpid()` | lines 82–83 |
| Idle loop | `while (done < n) pause();` | line 146 |

`SIGSTOP` and `SIGKILL` cannot be caught, blocked or ignored by a process. So, like a real user process facing the timer interrupt, a child **cannot refuse** to give up the CPU.

## 2. Process states

```
 fork() + raise(SIGSTOP)        SIGCONT (dispatch)
 ----------------------> READY ------------------> RUNNING ----SIGKILL----> TERMINATED
                           ^                          |        (remaining = 0)
                           +---- SIGSTOP (quantum) ---+
```

| State | Meaning | What Linux shows (`ps` STAT) |
| --- | --- | --- |
| Ready | In the ready queue, waiting for the CPU | `T` (stopped) |
| Running | Has the CPU; prints `P<id> working` every 0.5 s | `S` (in `usleep`) or `R` |
| Terminated | Burst time finished; killed and reaped | gone |

## 3. Data structures (lines 20–43)

```c
typedef struct {
    int id, at, bt;         /* input: id, arrival time, burst time */
    int remaining, ct;      /* remaining burst, completion time    */
    pid_t pid;              /* real Linux PID of the child         */
} Process;
```

| Variable | Meaning |
| --- | --- |
| `p[]`, `quantum` | The workload and quantum; the `EDIT HERE` block (lines 26–34) |
| `n` | Number of processes, computed in `main()` |
| `queue[100]`, `front`, `rear` | Ready queue. Push = `queue[rear++] = i`, pop = `queue[front++]`. Empty when `front == rear` |
| `admitted[100]` | 1 once a process has entered the queue, so it is added only once |
| `gantt[100]` | `gantt[t]` = id of the process that ran during tick `t`, 0 = idle |
| `now` | Current time in ticks |
| `current` | Index in `p[]` of the running process, `-1` = CPU idle |
| `slice` | Ticks the running process has used in its current turn |
| `done` | Number of finished processes. `volatile sig_atomic_t` because the signal handler changes it while `main()` reads it in a loop |

## 4. Functions

### `admit()` (lines 46–54)

Scans all processes and pushes every one that has arrived (`at <= now`) and is not yet admitted onto the back of the ready queue. Index order is used, so processes with the same arrival time enter in the order they are listed.

### `dispatch()` (lines 57–65)

If the queue is empty, it returns and the CPU stays idle (`current == -1`). Otherwise it pops the front process, resets `slice = 0`, sends **`SIGCONT`** so the child continues running, and prints `t=.. SIGCONT -> Px runs`.

### `on_tick()` (lines 68–98), the scheduler

Runs on every `SIGALRM`, once per second. The order of the steps matters:

1. **Record the tick.** `gantt[now++]` stores who just ran (0 if idle), and the clock moves forward.
2. **Charge the tick.** If a process is running: `remaining--`, `slice++`.
3. **Admit new arrivals** with `admit()`. This happens *before* step 5, so a newly arrived process goes ahead of a process that is preempted in the same tick (standard Round Robin convention).
4. **Finished?** If `remaining == 0`: send **`SIGKILL`**, reap with `waitpid(pid, NULL, 0)` (no zombie is left), set `ct = now`, `done++`, free the CPU.
5. **Quantum used up?** Otherwise, if `slice == quantum`: send **`SIGSTOP`**, wait with `waitpid(..., WUNTRACED)` until the child has really stopped, push it to the back of the queue, free the CPU.
6. **Dispatch** the next process if the CPU is free.

`waitpid(..., WUNTRACED)` returns when the child *stops*, not only when it exits. This makes sure the preempted child is no longer running before the next one is resumed. Without it, two children could briefly run at the same time.

### `on_ctrl_c()` (lines 101–109)

The `SIGINT` handler. Without it, pressing Ctrl+C would kill the parent and could leave stopped children behind (stuck in state `T`). It sends `SIGKILL` to every child, reaps them, and exits with `_exit(1)`, which is safe to call inside a signal handler.

### `main()` (lines 111–166)

1. **Set up output.** `setvbuf(stdout, NULL, _IONBF, 0)` turns off buffering *before* `fork()`, so parent and child lines appear immediately and in time order.
2. **Create the processes** (lines 116–129). For each task, `fork()`:
   - **Child:** `raise(SIGSTOP)` stops itself at once (it starts in the Ready state). When later resumed, it loops forever printing `P<id> working (PID ...)` every 0.5 s. It never exits by itself; the scheduler kills it.
   - **Parent:** stores the PID, sets `remaining = bt`, and calls `waitpid(pid, NULL, WUNTRACED)` to wait until the child has actually stopped.
3. **Register handlers** (lines 131–136). `sigaction()` binds `SIGALRM → on_tick` and `SIGINT → on_ctrl_c`.
4. **Start** (lines 139–143). `admit()` + `dispatch()` start the first process at t = 0. Then `setitimer(ITIMER_REAL, {{1,0},{1,0}})` starts the timer: first signal after 1 s, then every 1 s.
5. **Wait** (line 146). `pause()` sleeps until any signal arrives. After each `on_tick()` the loop checks `done < n` again.
6. **Report** (lines 148–165). The timer is stopped. The program prints the Gantt chart, merging consecutive ticks of the same process, and a table with CT, TAT = CT − AT and WT = TAT − BT.

## 5. System calls used

| Call | Purpose |
| --- | --- |
| `fork()` | Create a child process for each task |
| `raise(SIGSTOP)` | Child stops itself right after creation |
| `kill(pid, sig)` | Send `SIGCONT`, `SIGSTOP`, `SIGKILL` to a child |
| `waitpid(pid, NULL, WUNTRACED)` | Wait until a child has stopped |
| `waitpid(pid, NULL, 0)` | Reap a killed child so no zombie is left |
| `sigaction()` | Install signal handlers |
| `setitimer(ITIMER_REAL, ...)` | Periodic `SIGALRM` (the "timer interrupt") |
| `pause()` | Parent sleeps until the next signal |
| `usleep()`, `getpid()` | Child paces its output and prints its PID |

## 6. Worked example (default workload, quantum = 2)

| Process | AT | BT |
| --- | --- | --- |
| P1 | 0 | 5 |
| P2 | 1 | 3 |
| P3 | 2 | 1 |
| P4 | 3 | 2 |

What happens at each tick that ends with a scheduling decision:

| t | Ran in the last tick | Action | Ready queue after (front first) |
| --- | --- | --- | --- |
| 0 | — | P1 admitted, `SIGCONT` P1 | — |
| 1 | P1 (rem 4) | P2 admitted | P2 |
| 2 | P1 (rem 3, slice 2) | P3 admitted; `SIGSTOP` P1; `SIGCONT` P2 | P3, P1 |
| 3 | P2 (rem 2) | P4 admitted | P3, P1, P4 |
| 4 | P2 (rem 1, slice 2) | `SIGSTOP` P2; `SIGCONT` P3 | P1, P4, P2 |
| 5 | P3 (rem 0) | `SIGKILL` P3 (CT 5); `SIGCONT` P1 | P4, P2 |
| 7 | P1 (rem 1, slice 2) | `SIGSTOP` P1; `SIGCONT` P4 | P2, P1 |
| 9 | P4 (rem 0) | `SIGKILL` P4 (CT 9); `SIGCONT` P2 | P1 |
| 10 | P2 (rem 0) | `SIGKILL` P2 (CT 10); `SIGCONT` P1 | — |
| 11 | P1 (rem 0) | `SIGKILL` P1 (CT 11); all done | — |

```
Gantt: 0 [P1] 2 [P2] 4 [P3] 5 [P1] 7 [P4] 9 [P2] 10 [P1] 11
```

| Process | CT | TAT | WT |
| --- | --- | --- | --- |
| P1 | 11 | 11 | 6 |
| P2 | 10 | 9 | 6 |
| P3 | 5 | 3 | 2 |
| P4 | 9 | 6 | 4 |
| **Average** | | **7.25** | **4.5** |

## 7. Other test cases

Change the `EDIT HERE` block, recompile, and compare with these hand-calculated results.

**CPU idle gap.** `{1, 0, 2}, {2, 4, 1}`, quantum 2. Nothing is ready between t = 2 and t = 4:

```
Gantt: 0 [P1] 2 [idle] 4 [P2] 5
```

**Large quantum behaves like FCFS.** Default workload, `quantum = 10`. No process is ever preempted:

```
Gantt: 0 [P1] 5 [P2] 8 [P3] 9 [P4] 11
CT = 5, 8, 9, 11   TAT = 5, 7, 7, 8 (avg 6.75)   WT = 0, 4, 6, 6 (avg 4)
```

**Quantum = 1.** Most context switches; shows how a small quantum spreads the CPU more evenly.

## 8. Limitations

- **Fixed-size arrays.** `queue[100]` never wraps around (`rear` only grows) and `gantt[100]` holds 100 ticks. Long workloads or many preemptions overflow them. Fix: a circular queue (`rear % SIZE`) or larger arrays.
- **Non-async-signal-safe calls in the handler.** `on_tick()` calls `printf()`. This is safe in practice here because `main()` does nothing but `pause()` while the timer runs. A stricter design sets a flag in the handler and does the work in the main loop.
- **Simulated time.** One tick is 1 s, and burst time is counted in ticks, not in measured CPU time. Context-switch overhead is not modelled. The real Linux scheduler still decides when the parent and the resumed child actually get a CPU core.
- **Fixed input and policy.** The workload is compiled in; only Round Robin is implemented; averages are not printed.
