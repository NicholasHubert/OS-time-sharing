# Dokumentasi Teknis: Simulasi Time-Sharing

[English](DOCUMENTATION.md) | **Bahasa Indonesia**

Dokumen ini menjelaskan cara kerja `time_sharing_signals.c`, sedetail yang dibutuhkan untuk mempresentasikannya di video demo dan untuk memodifikasinya. Cara compile dan menjalankan ada di [README.id.md](README.id.md).

## 1. Konsep

OS time-sharing memberi setiap proses jatah waktu singkat (**time quantum**) di CPU secara bergiliran. **Timer interrupt** dari hardware mengembalikan kendali ke kernel. **Scheduler** di kernel lalu memutuskan apakah proses yang sedang berjalan dilanjutkan, atau di-**preempt** dan proses berikutnya dari **ready queue** di-**dispatch**.

Program ini meniru mekanisme tersebut di user space:

```
            +-------------------------------+
            |  Kernel: timer ITIMER_REAL    |
            +---------------+---------------+
                            | SIGALRM tiap 1 detik  (= timer interrupt)
                            v
+-----------------------------------------------------------+
|  Parent process  (= scheduler kernel)                     |
|  on_tick(): hitung tick -> admit -> selesai? -> preempt?  |
|             -> dispatch                                   |
+------+--------------------+--------------------+----------+
       | SIGCONT            | SIGSTOP            | SIGKILL
       v                    v                    v
   +--------+          +--------+           +--------+
   |  P1    |          |  P2    |    ...    |  Pn    |   child process
   | (fork) |          | (fork) |           | (fork) |   (= task user)
   +--------+          +--------+           +--------+
```

| Konsep OS | Di dalam program | Lokasi |
| --- | --- | --- |
| Timer interrupt | `setitimer(ITIMER_REAL)` → `SIGALRM` tiap 1 detik | baris 143 |
| Interrupt handler / scheduler | `on_tick()` | baris 68–98 |
| Pembuatan proses | `fork()` | baris 118 |
| Ready queue | `queue[]`, `front`, `rear` (FIFO) | baris 37 |
| Dispatch | `kill(pid, SIGCONT)` di `dispatch()` | baris 63 |
| Preemption | `kill(pid, SIGSTOP)` | baris 90 |
| Terminasi | `kill(pid, SIGKILL)` + `waitpid()` | baris 82–83 |
| Idle loop | `while (done < n) pause();` | baris 146 |

`SIGSTOP` dan `SIGKILL` tidak bisa di-catch, di-block, atau diabaikan oleh proses. Jadi, sama seperti proses user terhadap timer interrupt, child **tidak bisa menolak** melepaskan CPU.

## 2. State proses

```
 fork() + raise(SIGSTOP)        SIGCONT (dispatch)
 ----------------------> READY ------------------> RUNNING ----SIGKILL----> TERMINATED
                           ^                          |        (remaining = 0)
                           +---- SIGSTOP (quantum) ---+
```

| State | Arti | Yang ditampilkan Linux (STAT di `ps`) |
| --- | --- | --- |
| Ready | Di ready queue, menunggu CPU | `T` (stopped) |
| Running | Memegang CPU; mencetak `P<id> working` tiap 0.5 detik | `S` (sedang `usleep`) atau `R` |
| Terminated | Burst time habis; di-kill dan di-reap | sudah hilang |

## 3. Struktur data (baris 20–43)

```c
typedef struct {
    int id, at, bt;         /* input: id, arrival time, burst time */
    int remaining, ct;      /* sisa burst, completion time         */
    pid_t pid;              /* PID Linux asli milik child          */
} Process;
```

| Variabel | Arti |
| --- | --- |
| `p[]`, `quantum` | Workload dan quantum; blok `EDIT HERE` (baris 26–34) |
| `n` | Jumlah proses, dihitung di `main()` |
| `queue[100]`, `front`, `rear` | Ready queue. Push = `queue[rear++] = i`, pop = `queue[front++]`. Kosong jika `front == rear` |
| `admitted[100]` | Bernilai 1 setelah proses masuk queue, supaya hanya ditambahkan sekali |
| `gantt[100]` | `gantt[t]` = id proses yang berjalan selama tick `t`, 0 = idle |
| `now` | Waktu saat ini dalam tick |
| `current` | Indeks di `p[]` dari proses yang sedang berjalan, `-1` = CPU idle |
| `slice` | Jumlah tick yang sudah dipakai proses yang berjalan pada gilirannya sekarang |
| `done` | Jumlah proses yang sudah selesai. Bertipe `volatile sig_atomic_t` karena diubah oleh signal handler sementara `main()` membacanya di dalam loop |

## 4. Fungsi

### `admit()` (baris 46–54)

Memeriksa semua proses dan memasukkan setiap proses yang sudah datang (`at <= now`) dan belum di-admit ke belakang ready queue. Urutannya mengikuti indeks, jadi proses dengan arrival time sama masuk sesuai urutan penulisannya.

### `dispatch()` (baris 57–65)

Jika queue kosong, fungsi langsung return dan CPU tetap idle (`current == -1`). Jika tidak, fungsi mengambil proses terdepan, mereset `slice = 0`, mengirim **`SIGCONT`** agar child berjalan lagi, dan mencetak `t=.. SIGCONT -> Px runs`.

### `on_tick()` (baris 68–98), sang scheduler

Dijalankan setiap kali `SIGALRM` datang, sekali per detik. Urutan langkahnya penting:

1. **Catat tick.** `gantt[now++]` menyimpan siapa yang baru saja berjalan (0 jika idle), lalu jam maju.
2. **Bebankan tick.** Jika ada proses yang berjalan: `remaining--`, `slice++`.
3. **Admit proses yang baru datang** dengan `admit()`. Langkah ini dilakukan *sebelum* langkah 5, sehingga proses yang baru datang mendapat antrian di depan proses yang di-preempt pada tick yang sama (konvensi standar Round Robin).
4. **Sudah selesai?** Jika `remaining == 0`: kirim **`SIGKILL`**, reap dengan `waitpid(pid, NULL, 0)` (tidak ada zombie yang tersisa), set `ct = now`, `done++`, bebaskan CPU.
5. **Quantum habis?** Jika belum selesai tetapi `slice == quantum`: kirim **`SIGSTOP`**, tunggu dengan `waitpid(..., WUNTRACED)` sampai child benar-benar berhenti, masukkan ke belakang queue, bebaskan CPU.
6. **Dispatch** proses berikutnya jika CPU kosong.

`waitpid(..., WUNTRACED)` kembali ketika child *berhenti* (stopped), bukan hanya ketika child keluar. Ini memastikan child yang di-preempt sudah benar-benar tidak berjalan sebelum child berikutnya dilanjutkan. Tanpa ini, dua child bisa sempat berjalan bersamaan.

### `on_ctrl_c()` (baris 101–109)

Handler untuk `SIGINT`. Tanpa handler ini, menekan Ctrl+C akan mematikan parent dan bisa meninggalkan child yang masih stopped (tertahan di state `T`). Fungsi ini mengirim `SIGKILL` ke semua child, me-reap mereka, lalu keluar dengan `_exit(1)`, yang aman dipanggil di dalam signal handler.

### `main()` (baris 111–166)

1. **Atur output.** `setvbuf(stdout, NULL, _IONBF, 0)` mematikan buffering *sebelum* `fork()`, sehingga baris dari parent dan child langsung muncul sesuai urutan waktu.
2. **Buat proses** (baris 116–129). Untuk setiap task, panggil `fork()`:
   - **Child:** `raise(SIGSTOP)` langsung menghentikan dirinya sendiri (mulai di state Ready). Saat nanti dilanjutkan, child terus-menerus mencetak `P<id> working (PID ...)` tiap 0.5 detik. Child tidak pernah keluar sendiri; scheduler yang akan meng-kill-nya.
   - **Parent:** menyimpan PID, mengisi `remaining = bt`, dan memanggil `waitpid(pid, NULL, WUNTRACED)` untuk menunggu sampai child benar-benar berhenti.
3. **Daftarkan handler** (baris 131–136). `sigaction()` menghubungkan `SIGALRM → on_tick` dan `SIGINT → on_ctrl_c`.
4. **Mulai** (baris 139–143). `admit()` + `dispatch()` menjalankan proses pertama pada t = 0. Lalu `setitimer(ITIMER_REAL, {{1,0},{1,0}})` menyalakan timer: sinyal pertama setelah 1 detik, lalu setiap 1 detik.
5. **Tunggu** (baris 146). `pause()` tidur sampai ada sinyal yang datang. Setiap selesai `on_tick()`, loop memeriksa lagi `done < n`.
6. **Laporan** (baris 148–165). Timer dimatikan. Program mencetak Gantt chart (tick berurutan dari proses yang sama digabung) dan tabel berisi CT, TAT = CT − AT, dan WT = TAT − BT.

## 5. System call yang dipakai

| Call | Fungsi |
| --- | --- |
| `fork()` | Membuat child process untuk setiap task |
| `raise(SIGSTOP)` | Child menghentikan dirinya sendiri tepat setelah dibuat |
| `kill(pid, sig)` | Mengirim `SIGCONT`, `SIGSTOP`, `SIGKILL` ke child |
| `waitpid(pid, NULL, WUNTRACED)` | Menunggu sampai child benar-benar berhenti |
| `waitpid(pid, NULL, 0)` | Me-reap child yang sudah di-kill agar tidak menjadi zombie |
| `sigaction()` | Memasang signal handler |
| `setitimer(ITIMER_REAL, ...)` | `SIGALRM` periodik (sebagai "timer interrupt") |
| `pause()` | Parent tidur sampai sinyal berikutnya |
| `usleep()`, `getpid()` | Child mengatur jeda output dan mencetak PID-nya |

## 6. Contoh perhitungan (workload bawaan, quantum = 2)

| Proses | AT | BT |
| --- | --- | --- |
| P1 | 0 | 5 |
| P2 | 1 | 3 |
| P3 | 2 | 1 |
| P4 | 3 | 2 |

Yang terjadi pada setiap tick yang berakhir dengan keputusan penjadwalan:

| t | Berjalan di tick sebelumnya | Aksi | Ready queue setelahnya (depan duluan) |
| --- | --- | --- | --- |
| 0 | — | P1 di-admit, `SIGCONT` P1 | — |
| 1 | P1 (sisa 4) | P2 di-admit | P2 |
| 2 | P1 (sisa 3, slice 2) | P3 di-admit; `SIGSTOP` P1; `SIGCONT` P2 | P3, P1 |
| 3 | P2 (sisa 2) | P4 di-admit | P3, P1, P4 |
| 4 | P2 (sisa 1, slice 2) | `SIGSTOP` P2; `SIGCONT` P3 | P1, P4, P2 |
| 5 | P3 (sisa 0) | `SIGKILL` P3 (CT 5); `SIGCONT` P1 | P4, P2 |
| 7 | P1 (sisa 1, slice 2) | `SIGSTOP` P1; `SIGCONT` P4 | P2, P1 |
| 9 | P4 (sisa 0) | `SIGKILL` P4 (CT 9); `SIGCONT` P2 | P1 |
| 10 | P2 (sisa 0) | `SIGKILL` P2 (CT 10); `SIGCONT` P1 | — |
| 11 | P1 (sisa 0) | `SIGKILL` P1 (CT 11); semua selesai | — |

```
Gantt: 0 [P1] 2 [P2] 4 [P3] 5 [P1] 7 [P4] 9 [P2] 10 [P1] 11
```

| Proses | CT | TAT | WT |
| --- | --- | --- | --- |
| P1 | 11 | 11 | 6 |
| P2 | 10 | 9 | 6 |
| P3 | 5 | 3 | 2 |
| P4 | 9 | 6 | 4 |
| **Rata-rata** | | **7.25** | **4.5** |

## 7. Test case lain

Ubah blok `EDIT HERE`, compile ulang, lalu bandingkan dengan hasil hitungan manual berikut.

**CPU idle.** `{1, 0, 2}, {2, 4, 1}`, quantum 2. Tidak ada proses yang siap antara t = 2 dan t = 4:

```
Gantt: 0 [P1] 2 [idle] 4 [P2] 5
```

**Quantum besar berperilaku seperti FCFS.** Workload bawaan, `quantum = 10`. Tidak ada proses yang pernah di-preempt:

```
Gantt: 0 [P1] 5 [P2] 8 [P3] 9 [P4] 11
CT = 5, 8, 9, 11   TAT = 5, 7, 7, 8 (rata-rata 6.75)   WT = 0, 4, 6, 6 (rata-rata 4)
```

**Quantum = 1.** Context switch paling banyak; menunjukkan bagaimana quantum kecil membagi CPU lebih merata.

## 8. Keterbatasan

- **Array berukuran tetap.** `queue[100]` tidak pernah berputar (`rear` hanya bertambah) dan `gantt[100]` hanya menampung 100 tick. Workload panjang atau preemption yang banyak akan membuatnya overflow. Solusi: circular queue (`rear % SIZE`) atau array yang lebih besar.
- **Pemanggilan fungsi yang tidak async-signal-safe di handler.** `on_tick()` memanggil `printf()`. Dalam praktiknya aman di sini karena `main()` hanya menjalankan `pause()` selama timer aktif. Desain yang lebih ketat cukup men-set flag di handler dan mengerjakan sisanya di main loop.
- **Waktu simulasi.** Satu tick = 1 detik, dan burst time dihitung dalam tick, bukan waktu CPU yang diukur. Overhead context switch tidak dimodelkan. Scheduler Linux yang asli tetap menentukan kapan parent dan child yang dilanjutkan benar-benar mendapat core CPU.
- **Input dan algoritma tetap.** Workload ditulis langsung di kode; hanya Round Robin yang diimplementasikan; rata-rata tidak dicetak.
