# Simulasi Time-Sharing dengan Signal dan Timer

[English](README.md) | **Bahasa Indonesia**

Studi kasus AOL untuk mata kuliah **COMP6697001 Operating Systems** (2026-2027, semester 1).

Program C ini menyimulasikan **sistem time-sharing** dengan penjadwalan **Round Robin** di Linux. Setiap task adalah child process sungguhan. Parent process berperan sebagai scheduler dan mengendalikannya hanya dengan **signal POSIX** dan **interval timer**:

| Konsep OS | Cara program melakukannya |
| --- | --- |
| Timer interrupt | `setitimer()` mengirim `SIGALRM` setiap 1 detik (1 tick = 1 satuan waktu) |
| Scheduler | `on_tick()`, handler untuk `SIGALRM` |
| Dispatch proses | `kill(pid, SIGCONT)` |
| Preempt proses | `kill(pid, SIGSTOP)` |
| Proses selesai | `kill(pid, SIGKILL)` + `waitpid()` |

## Kebutuhan

- Linux atau UNIX lain (program memakai `fork()`, `SIGSTOP`/`SIGCONT` dan `setitimer()`, jadi **tidak** bisa dijalankan di Windows; gunakan VM Linux, WSL 2 atau dual boot)
- GCC

```bash
sudo apt update
sudo apt install -y build-essential
gcc --version
```

## Compile dan menjalankan

```bash
git clone https://github.com/NicholasHubert/OS-time-sharing
cd OS-time-sharing
gcc -Wall -o time_sharing_signals time_sharing_signals.c
./time_sharing_signals
```

Dengan workload bawaan, program berjalan sekitar 11 detik. Tekan `Ctrl+C` untuk berhenti lebih awal; semua child process akan di-kill dan dibersihkan.

## Konfigurasi

Ubah blok bertanda `EDIT HERE` di `time_sharing_signals.c`, lalu compile ulang:

```c
Process p[] = {
    { .id = 1, .at = 0, .bt = 5 },   /* id, arrival time, burst time */
    { .id = 2, .at = 1, .bt = 3 },
    { .id = 3, .at = 2, .bt = 1 },
    { .id = 4, .at = 3, .bt = 2 },
};
int quantum = 2;
```

Jaga total burst time di bawah 100 tick, karena array ready queue dan Gantt hanya punya 100 slot.

## Contoh output

Baris dari scheduler untuk workload bawaan (baris `P<id> working (PID ...)` yang dicetak child tidak ditampilkan; PID berbeda di setiap run):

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

AT = arrival time (waktu datang), BT = burst time (lama eksekusi), CT = completion time (waktu selesai), TAT = turnaround time (CT − AT), WT = waiting time (TAT − BT). Rata-rata TAT = 7.25, rata-rata WT = 4.5.

## Melihat proses yang berjalan

Saat program berjalan, buka terminal kedua:

```bash
watch -n 0.5 'ps -eo pid,ppid,stat,cmd | grep [t]ime_sharing'
```

Child yang menunggu di ready queue berstatus `T` (stopped); child yang sedang berjalan berstatus `S` atau `R`.

## Isi repository

| File | Keterangan |
| --- | --- |
| `time_sharing_signals.c` | Source code |
| `README.md` / `README.id.md` | File ini (English / Bahasa Indonesia) |
| `DOCUMENTATION.md` / `DOCUMENTATION.id.md` | Penjelasan detail desain dan kode (English / Bahasa Indonesia) |
