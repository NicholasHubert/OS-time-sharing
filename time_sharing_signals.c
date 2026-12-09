/*
 * Time-Sharing Simulation (Round Robin) using SIGNALS and TIMERS
 *
 *   setitimer  -> sends SIGALRM every 1 second (1 tick = 1 time unit)
 *   on_tick()  -> the scheduler, runs on every SIGALRM
 *   SIGCONT    -> give the CPU to a process
 *   SIGSTOP    -> take the CPU away (preempt)
 *   SIGKILL    -> process finished
 *
 * Compile: gcc time_sharing_signals.c -o time_sharing_signals   (Linux only)
 */

#define _DEFAULT_SOURCE
#include <stdio.h>
#include <signal.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/wait.h> // cuman bisa di linux

typedef struct {
    int id, at, bt;         /* input                       */
    int remaining, ct;      /* filled during the run       */
    pid_t pid;              /* real Linux process ID       */
} Process;

/* ===== EDIT HERE ===== */
Process p[] = {
    { .id = 1, .at = 0, .bt = 5 },
    { .id = 2, .at = 1, .bt = 3 },
    { .id = 3, .at = 2, .bt = 1 },
    { .id = 4, .at = 3, .bt = 2 },
};
int quantum = 2;
/* ===================== */

int n;
int queue[100], front = 0, rear = 0;    /* ready queue (FIFO)         */
int admitted[100];                      /* already in the queue?      */
int gantt[100];                         /* who ran in each tick       */
int now = 0;                            /* current time (ticks)       */
int current = -1;                       /* running process, -1 = idle */
int slice = 0;                          /* ticks used in this turn    */
volatile sig_atomic_t done = 0;         /* finished processes         */

/* Put newly arrived processes into the ready queue */
void admit(void)
{
    for (int i = 0; i < n; i++) {
        if (!admitted[i] && p[i].at <= now) {
            queue[rear++] = i;
            admitted[i] = 1;
        }
    }
}

/* Give the CPU to the process at the front of the queue */
void dispatch(void)
{
    if (front == rear) return;              /* queue empty: CPU idle */

    current = queue[front++];
    slice = 0;
    kill(p[current].pid, SIGCONT);
    printf("t=%-2d SIGCONT -> P%d runs\n", now, p[current].id);
}

/* SIGALRM handler = the scheduler (runs every tick) */
void on_tick(int sig)
{
    (void)sig;
    if (done == n) return;

    gantt[now++] = (current == -1) ? 0 : p[current].id;
    if (current != -1) {
        p[current].remaining--;
        slice++;
    }

    admit();                                /* new arrivals first */

    if (current != -1 && p[current].remaining == 0) {
        kill(p[current].pid, SIGKILL);      /* finished */
        waitpid(p[current].pid, NULL, 0);
        p[current].ct = now;
        printf("t=%-2d SIGKILL -> P%d finished\n", now, p[current].id);
        done++;
        current = -1;
    }
    else if (current != -1 && slice == quantum) {
        kill(p[current].pid, SIGSTOP);      /* quantum over: preempt */
        waitpid(p[current].pid, NULL, WUNTRACED);
        queue[rear++] = current;            /* back of the queue */
        printf("t=%-2d SIGSTOP -> P%d preempted\n", now, p[current].id);
        current = -1;
    }

    if (current == -1) dispatch();
}

/* Ctrl+C: kill all children before quitting */
void on_ctrl_c(int sig)
{
    (void)sig;
    for (int i = 0; i < n; i++) {
        kill(p[i].pid, SIGKILL);
        waitpid(p[i].pid, NULL, 0);
    }
    _exit(1);
}

int main(void)
{
    n = sizeof(p) / sizeof(p[0]);
    setvbuf(stdout, NULL, _IONBF, 0);       /* print immediately */

    /* 1. Create one child process per task, stopped at the start */
    for (int i = 0; i < n; i++) {
        pid_t pid = fork();
        if (pid == 0) {                     /* child */
            raise(SIGSTOP);                 /* wait for the CPU */
            while (1) {
                printf("       P%d working (PID %d)\n", p[i].id, getpid());
                usleep(500000);
            }
        }
        p[i].pid = pid;                     /* parent */
        p[i].remaining = p[i].bt;
        waitpid(pid, NULL, WUNTRACED);
    }

    /* 2. Register signal handlers */
    struct sigaction sa = {0};
    sa.sa_handler = on_tick;
    sigaction(SIGALRM, &sa, NULL);
    sa.sa_handler = on_ctrl_c;
    sigaction(SIGINT, &sa, NULL);

    /* 3. Start: first dispatch, then a timer that fires every 1 second */
    admit();
    dispatch();

    struct itimerval timer = { {1, 0}, {1, 0} };   /* {interval}, {first} */
    setitimer(ITIMER_REAL, &timer, NULL);

    /* 4. Sleep until all processes are done (on_tick does the work) */
    while (done < n) pause();

    struct itimerval off = {0};
    setitimer(ITIMER_REAL, &off, NULL);

    /* 5. Results */
    printf("\nGantt Chart:\n0");
    for (int t = 0; t < now; t++) {
        if (t + 1 < now && gantt[t + 1] == gantt[t]) continue;
        if (gantt[t] == 0) printf(" [idle] %d", t + 1);
        else               printf(" [P%d] %d", gantt[t], t + 1);
    }

    printf("\n\nPID\tAT\tBT\tCT\tTAT\tWT\n");
    for (int i = 0; i < n; i++) {
        int tat = p[i].ct - p[i].at;
        printf("P%d\t%d\t%d\t%d\t%d\t%d\n",
               p[i].id, p[i].at, p[i].bt, p[i].ct, tat, tat - p[i].bt);
    }
    return 0;
}