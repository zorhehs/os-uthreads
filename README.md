# Topic 2: User-Level Threads (uthread)

A small many-to-one thread library in C. It has create, yield, exit and join,
context switching with `ucontext`, and timer-based preemption with
`setitimer` and `SIGVTALRM`. It is tested and compared with pthreads. As an
extension it also has a simple mutex, with a test that shows a race condition
and its fix.

## Files

| File | Purpose |
|---|---|
| `uthread.h`, `uthread.c` | the library |
| `test_basic.c` | create, yield, exit, join and round-robin order |
| `test_preempt.c` | preemption with no yield calls, on and off |
| `test_edge.c` | edge cases |
| `test_blocking.c` | many-to-one weakness: one blocking call stops every uthread |
| `test_race.c` | extension: race condition on a shared counter, fixed with the mutex |
| `bench.c` | uthreads vs pthreads comparison |
| `visual.c`, `visualizer/` | visual simulation: records a real run and replays it as an animated scheduler page in a browser |
| `Makefile`, `run_all.sh` | build and run everything |
| `docs/report/` | the project report in IEEE conference format (`report.pdf`) and its LaTeX source |
| `EXPLAIN.md` | every function explained, viva questions, small changes |
| `results/` | saved output of every program from a real run |
| `charts/` | bar charts of the benchmark numbers in `results/bench.csv`, as SVG and PNG |

## Library API

```c
void uthread_init(int preempt_on, int quantum_ms);
int  uthread_create(void (*fn)(void *), void *arg);
void uthread_yield(void);
void uthread_exit(void);
int  uthread_join(int tid);
int  uthread_self(void);
long uthread_switches(void);
void uthread_mutex_lock(int *mutex);
void uthread_mutex_unlock(int *mutex);
```

- `uthread_init` must be called first, from main. `preempt_on = 0` gives
  cooperative mode. `quantum_ms <= 0` means the default of 10 ms.
- `uthread_create` returns the new tid, or -1 if all 64 slots are used.
- `uthread_join` returns 0 when the thread has ended, or -1 for a bad tid.
- `uthread_switches` is an extra helper that returns the number of context
  switches. The tests and the benchmark use it.
- `uthread_mutex_lock` and `uthread_mutex_unlock` are an extension. A mutex
  is an `int` that starts at 0. Only one thread at a time can hold it; a
  thread that finds it taken yields until it is free.

## Build

Needs Linux with `gcc` and `make`. No root is needed.

```bash
make
```

```bash
make clean
```

The build uses `gcc -Wall -Wextra -O2` and gives no warnings
(`results/build.txt`).

## Running on macOS or Windows

The library needs Linux. On another system, run it in an Ubuntu container
with Docker Desktop. Build a small image once:

```bash
printf 'FROM ubuntu:24.04\nRUN apt-get update && apt-get install -y --no-install-recommends gcc libc6-dev make && useradd -m student\nUSER student\nWORKDIR /work\n' | docker build -t uthread-ubuntu -
```

Then, from this folder, open an Ubuntu shell as a normal (non-root) user and
use `make` and the programs exactly as on Linux:

```bash
docker run --rm -it -v "$PWD":/work -w /work uthread-ubuntu bash
```

## Run

Everything at once, with every output saved in `results/`:

```bash
./run_all.sh
```

Or one program at a time: `./test_basic`, `./test_preempt`, `./test_edge`,
`./test_blocking`, `./test_race`, `./bench`. Each test prints `PASS` or `FAIL` for every
check and ends with a `RESULT` line. The exit code is 0 only if all checks
passed. The whole script takes about 40 seconds.

## Test inputs used

The programs take no command-line input. The inputs are fixed constants in
the source so that every run is the same.

| Program | Inputs |
|---|---|
| `test_basic` | 3 threads, 3 steps each, cooperative mode |
| `test_preempt` | 3 threads, 8 chunks of 100,000,000 loop steps each, no yield; run once with preemption on (10 ms quantum) and once off |
| `test_edge` | 65 create calls against a 64-slot table; join on -1, 64, 9999, 40 (never created) and on itself; 3 threads each adding 1..400,000,000 with a 1 ms quantum |
| `test_blocking` | 1 thread calling `sleep(2)` and 2 threads doing 200,000,000 loop steps, first as uthreads (preemption on), then as pthreads |
| `test_race` | 3 threads each add 1 to a shared counter 300,000 times with a 1 ms quantum, once without and once with the mutex; expected total 900,000 |
| `bench` | A: N = 10, 100, 1000 empty threads. B: 2 threads, 1,000,000 `uthread_yield` calls each, and 200,000 `sched_yield` calls each for pthreads pinned to one CPU. C: 800,000,000 arithmetic steps split over 1, 2 and 4 threads, uthreads with a 10 ms quantum. Every measurement is repeated 5 times and averaged |

## Machine used for the results

All output below is copied from `results/`, produced by one run of
`./run_all.sh` as a non-root user. From `results/machine.txt`:

```
Linux 6.12.76-linuxkit aarch64
PRETTY_NAME="Ubuntu 24.04.5 LTS"
gcc (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0
cores: 8
user: student (uid 1001)
Sat Nov 14 18:15:02 UTC 2026
```

This is Ubuntu 24.04 running in a Docker container on an 8-core Apple Silicon
Mac, so the CPU is 64-bit ARM and not x86-64. Timings on another machine will
be different, and they also change a little from run to run.

## Sample output

### test_basic (`results/test_basic.txt`)

```
TEST BASIC: create, yield, exit, join (cooperative mode)
created thread 1 with tid 1
created thread 2 with tid 2
created thread 3 with tid 3
PASS: create returns tids 1, 2, 3
PASS: main is thread 0
PASS: no thread runs before main gives up the CPU
  thread 1 (tid 1) step 1
  thread 2 (tid 2) step 1
  thread 3 (tid 3) step 1
  thread 1 (tid 1) step 2
  thread 2 (tid 2) step 2
  thread 3 (tid 3) step 2
  thread 1 (tid 1) step 3
  thread 2 (tid 2) step 3
  thread 3 (tid 3) step 3
PASS: join on thread 1 returns 0
PASS: join returned only after thread 1 ended
PASS: join on threads 2 and 3 returns after they ended
run order: 1 2 3 1 2 3 1 2 3
PASS: round-robin order is 1 2 3 1 2 3 1 2 3
PASS: uthread_self is correct inside every thread
PASS: code after uthread_exit never runs
context switches: 13
RESULT test_basic: PASS
```

### test_preempt (`results/test_preempt.txt`)

Lines for chunks 3 to 6 are cut here and shown as `...`. The full output is
in the file.

```
TEST PREEMPT: 3 busy threads, 8 chunks each, no yield calls

Run 1: preemption ON, quantum 10 ms
  thread 1 finished chunk 1
  thread 2 finished chunk 1
  thread 3 finished chunk 1
  thread 1 finished chunk 2
  thread 2 finished chunk 2
  thread 3 finished chunk 2
  ...
  thread 2 finished chunk 7
  thread 1 finished chunk 7
  thread 3 finished chunk 7
  thread 2 finished chunk 8
  thread 1 finished chunk 8
  thread 3 finished chunk 8
when thread 1 ended: thread 2 had 8 chunks, thread 3 had 7
context switches: 119
PASS: all threads finished all chunks
PASS: threads 2 and 3 made progress before thread 1 ended
PASS: more switches than the 4 a cooperative run needs

Run 2: preemption OFF (cooperative), same threads
  thread 1 finished chunk 1
  thread 1 finished chunk 2
  ...
  thread 1 finished chunk 7
  thread 1 finished chunk 8
  thread 2 finished chunk 1
  thread 2 finished chunk 2
  ...
  thread 2 finished chunk 7
  thread 2 finished chunk 8
  thread 3 finished chunk 1
  thread 3 finished chunk 2
  ...
  thread 3 finished chunk 7
  thread 3 finished chunk 8
when thread 1 ended: thread 2 had 0 chunks, thread 3 had 0
context switches: 4
PASS: all threads finished all chunks
PASS: thread 1 ran to the end before 2 and 3 started
PASS: only 4 switches: main to 1, 1 to 2, 2 to 3, 3 to main

RESULT test_preempt: PASS
```

With preemption on, the three threads move forward together although none of
them calls yield. With it off, thread 1 runs to the end before thread 2
starts.

### test_edge (`results/test_edge.txt`)

```
TEST EDGE: edge cases

Case 1: no threads created
PASS: self is 0 and no switch happened

Case 2: yield with only main
PASS: yield returns to main and no switch happened

Case 3: more than MAX_THREADS (64)
  asked for 65 threads, got 63
PASS: exactly MAX_THREADS - 1 creates succeed (main uses one slot)
PASS: the extra creates return -1
PASS: all of them can be joined
PASS: a freed slot is reused by the next create

Case 4: function returns without calling uthread_exit
PASS: thread ran, ended cleanly and join returned 0

Case 5: join on an invalid tid
PASS: join(-1) returns -1
PASS: join(MAX_THREADS) returns -1
PASS: join(9999) returns -1
PASS: join on a tid that was never created returns -1
PASS: join on itself returns -1

Case 6: join on an already finished thread
PASS: thread already finished before join
PASS: join on the finished thread returns 0 at once
PASS: a second join on the same tid returns -1

Case 7: 1 ms quantum, 3 busy threads
  context switches: 470
PASS: all three sums are correct after many preemptions
PASS: more than 100 switches happened

RESULT test_edge: PASS
```

### test_blocking (`results/test_blocking.txt`)

```
TEST BLOCKING: one thread calls sleep(2)

Part 1: uthreads (many-to-one), preemption ON
  thread        started at   ended at
  A sleep(2)      0.000 s     2.002 s
  B quick work    2.002 s     2.170 s
  C quick work    2.013 s     2.174 s
  total time      2.174 s
PASS: B and C could not start until the sleep ended

Part 2: pthreads (one-to-one)
  thread        started at   ended at
  A sleep(2)      0.000 s     2.001 s
  B quick work    0.000 s     0.072 s
  C quick work    0.000 s     0.073 s
  total time      2.002 s
PASS: B and C started and ended while A was still sleeping

RESULT test_blocking: PASS
```

With uthreads the kernel sees one thread, so when A sleeps the whole process
sleeps and B and C cannot start for 2 seconds, even with preemption on. With
pthreads B and C finish while A is still asleep.

### test_race (`results/test_race.txt`)

```
TEST RACE: 3 threads add 1 to a shared counter 300000 times each
preemption ON, quantum 1 ms, expected total 900000

Run 1: no mutex
  context switches: 185
  total: 305654, lost updates: 594346
PASS: without a mutex some updates are lost (race condition)

Run 2: with uthread_mutex_lock and uthread_mutex_unlock
  context switches: 884
  total: 900000, lost updates: 0
PASS: with the mutex the total is exactly right

RESULT test_race: PASS
```

Adding 1 to the counter is a read, an add and a write. Without the mutex the
timer can stop a thread between its read and its write, and when it runs
again it writes an old value over the other threads' work, so most updates
are lost. With the mutex only one thread at a time can be between the read
and the write, and the total is exact.

### bench (`results/bench.txt`, also `results/bench.csv`)

```
BENCHMARK: uthreads vs pthreads
CPU cores on this machine: 8
every number is the average of 5 runs

A. create and finish N threads
  N            uthreads       pthreads
  10              0.041          0.309   ms total
  100             0.374          5.368   ms total
  1000            2.512         36.449   ms total
  10              4.107         30.925   us per thread
  100             3.742         53.681   us per thread
  1000            2.512         36.449   us per thread

B. cost of one context switch, 2 threads
          uthread_yield    sched_yield
  2             785.342        477.385   ns per switch
  kernel context switches in the last pthread run: 400005 for 400000 sched_yield calls

C. CPU-bound job of 800000000 steps split over T threads
  T            uthreads       pthreads
  1             958.683        874.554   ms wall clock
  2             814.426        436.605   ms wall clock
  4             858.638        274.030   ms wall clock
  1               1.000          1.000   times faster than T=1
  2               1.177          2.003   times faster than T=1
  4               1.117          3.191   times faster than T=1

saved results/bench.csv
```

What the numbers show:

- **A. Create.** A uthread is much cheaper to create and finish than a
  pthread, 8 to 15 times in this run. A uthread needs a `malloc` and a
  `makecontext`. A pthread needs the kernel to build a new kernel thread.
  Both sides create and join in batches of at most 63 threads, because the
  uthread table has 64 slots and joined slots are reused.
- **B. Context switch.** In this run one `uthread_yield` cost 1.6 times as
  much as one `sched_yield` (785 ns against 477 ns). This is not what the
  textbook suggests, and the reason is system calls: a yield makes three
  (`sigprocmask` in `lock`, the signal mask save and restore inside glibc's
  `swapcontext`, and `sigprocmask` in `unlock`), while `sched_yield` makes
  one. As a check, in an earlier run the two `sigprocmask` calls in `lock`
  and `unlock` were removed in a scratch copy and the benchmark was run
  again: the uthread switch then cost 361.679 ns against 364.031 ns for
  `sched_yield`. That copy is not part of the submission, because preemption
  needs those calls. The two pthreads are pinned to one CPU so that
  `sched_yield` really switches threads; the kernel counted 400005 context
  switches for 400000 calls.
- **C. CPU-bound job.** Splitting the job over more uthreads gives no real
  speedup (1.18 and 1.12 times, which is run-to-run noise), because all
  uthreads share one kernel thread and so one core. pthreads were 2.0 times
  faster with 2 threads and 3.2 times faster with 4.

### Charts

The same benchmark numbers as bar charts, for slides:

![Create cost](charts/bench_a_create.png)

![Context switch cost](charts/bench_b_switch.png)

![CPU-bound job](charts/bench_c_cpu.png)

## Visualizer

`visual.c` runs six scenarios with the real library and records, every
50 microseconds, which thread is on the CPU. It draws each run in the terminal,
writes the result to `visualizer/trace.js`, and `visualizer/index.html` replays
it as one page.

In the terminal there is one row per thread. Each of the 44 columns shows what
that thread was doing at the middle of that slice of time, so with uthreads only
one thread is running in any column, while pthreads overlap. For the preemptive
runs without `sleep`, only the first nine quanta (90 ms or 18 ms) are drawn,
because short turns would blur together over a whole run. `first` is when the
thread first got the CPU and `done` is when it finished, in milliseconds. The
rows are coloured when the output is a terminal. Output of one run:

```text
█ running   z asleep   . waiting for a turn   blank: finished

Cooperative, no preemption
  T1 █████████████                                 first    0  done  368
  T2 .............████████████████                 first  368  done  797
  T3 .............................███████████████  first  797  done 1231
  all done in 1231 ms, 4 thread switches

Preemptive, 10 ms quantum
  T1 █████..........█████..........█████.........  first    0  done 1355
  T2 .....█████..........█████..........█████....  first   11  done 1364
  T3 ..........█████..........█████..........████  first   21  done 1354
  only the first 90 ms are drawn
  all done in 1364 ms, 140 thread switches

Preemptive, 2 ms quantum
  T1 ██████..........█████..........████.........  first    0  done 1297
  T2 ......█████..........█████..........████....  first    3  done 1298
  T3 ...........█████..........████..........████  first    5  done 1300
  only the first 18 ms are drawn
  all done in 1300 ms, 654 thread switches

Blocking call, uthreads
  T1 .....█zzzzzzzzzzzzzzzzzz██.....██.....███..   first    0  done 2424
  T2 ..███.......................███.....██......  first   10  done 2462
  T3 ██........................██.....███.....███  first   20  done 2454
  all done in 2462 ms, 149 thread switches

Blocking call, pthreads
  T1 ████zzzzzzzzzzzzzzzzzzzzzzzzzzzzz███████████  first    0  done 1536
  T2 ███████████████                               first    0  done  511
  T3 ███████████████                               first    0  done  511
  all done in 1536 ms, switching done by the kernel

Busy work, pthreads
  T1 ████████████████████████████████████████████  first    0  done  547
  T2 ████████████████████████████████████████████  first    0  done  547
  T3 ████████████████████████████████████████████  first    0  done  543
  all done in 547 ms, switching done by the kernel

saved visualizer/trace.js, open visualizer/index.html in a browser
```

At the top is a grid of squares for the selected run. Each square is a few
milliseconds of CPU time, in the colour of the thread that got it, and they
appear in place as the run plays; a grey square is that long with no thread
running. Pointing at a square shows its thread, its length and its time in the
run. Further down is an animated scheduler diagram: T1, T2 and T3 move
between the ready queue, the CPU, the blocked box and the finished box, and the
arrow for each change (dispatch, timer signal, `sleep()`, wakes up, finishes)
lights up when it happens. In the preemptive scenarios a bar in the CPU box
fills up as the running thread uses its quantum, the blocked box counts down to
the end of `sleep(1)`, and the ready queue marks which thread runs next. The
diagram also shows each thread's CPU time so far; below it is a timeline with one row per thread. A sentence above
the diagram says what has just happened. So that the switches can be followed,
the replay is paced by scheduling step, not by the clock: each step is held for
about a second and a half, and long stretches of the same round-robin pattern
are fast-forwarded and labelled as such. All times shown are the measured
ones. Cards above the
diagram report the main events of the run, and clicking them opens the list.
The page has a
light and a dark theme: the three threads are three shades of red in the light
one and three shades of purple in the dark one, and idle time is grey in both.

Further down, the two blocking runs are drawn one above the other on the same
time scale, with the sleep hatched and a mark where T2 finished in each. Last
comes a table with one row per run: total time, thread switches, and for each
thread its response time (first turn) and turnaround time (finish). Clicking a
row plays that run. Everything in both is worked out from `trace.js`.

The scenarios are: cooperative with no preemption; preemptive with a 10 ms
and a 2 ms quantum by default; a thread calling `sleep(1)` with uthreads and with
pthreads; and the same busy work with pthreads.

Run it inside Linux (or the Docker shell), then open the page in any browser:

```bash
make visual && ./visual
```

```bash
open visualizer/index.html
```

The two quanta can be changed without editing any code. Give one or two values
from 1 to 100 ms, then reload the page; its labels and numbers follow the new
recording. The first value is also used for the blocking uthreads run.

```bash
./visual 20 5
```

`open` is the macOS command; on Linux use `xdg-open`. The page needs no
internet and no server. Pick a run from the list beside the diagram; picking it
again starts it over. Space plays or pauses, the `‹ Back` and `Next ›` buttons
(or the `,` and `.` keys) step to the previous or next scheduling event, the
left and right arrow keys change the scenario, and dragging on the timeline
moves the playhead. The 0.5x, 1x and 2x buttons set the pace. With
"Autoplay" on, the next scenario starts by itself when one ends. The fonts are
ones that come with macOS, so other systems show similar fonts instead. The
trace in the repository is from a real run; running `./visual` again replaces
it with a new one.

![Visualizer, blocking call with uthreads](visualizer/screenshot.png)

## Extra checks

Two more checks were run on copies of the final code. Their output is not in
`results/`.

- **Memory check with valgrind 3.22 (memcheck).** `test_basic`, `test_edge`,
  `test_preempt`, `test_race` and `test_blocking` were run under valgrind. Every test freed all of its heap memory, so there are no
  leaks (for example `test_edge`: 70 allocs, 70 frees). Out of the box
  valgrind prints "client switching stacks?" and reports errors on the thread
  stacks, because it does not know that a `malloc`'d block is being used as a
  stack. With one extra line in a scratch copy that tells valgrind about each
  stack (`VALGRIND_STACK_REGISTER`), every test reported 0 errors. That line
  is not in the submitted code because it needs the valgrind headers. Under
  valgrind the timing check in `test_blocking` fails, because valgrind slows
  the program so much that the pthreads no longer finish before the sleep
  ends; this is a timing effect and not a memory error.
- **x86-64 check.** The whole of `run_all.sh` was run on x86-64 Ubuntu 24.04
  (gcc 13.3.0) under Docker's CPU emulation on the same Mac. It built with no
  warnings and all five tests passed. Its benchmark times are not reported
  because emulated timings are not meaningful, but the pattern was the same.
  It has not been run on real x86-64 hardware.

## Known limits

- One blocking system call blocks every uthread (shown by `test_blocking`).
- uthreads never use more than one core (shown by benchmark C).
- Under preemption, threads must not call C library functions that are not
  reentrant, such as `printf` or `malloc`, because the timer can stop one
  thread inside the function and another thread can enter it. The busy
  threads in `test_preempt` print with `write` for this reason.
- `errno` is shared by all uthreads, because it belongs to the one kernel
  thread. A preempted thread can find it changed by another thread.
- The mutex is a simple one: a waiting thread yields in a loop, there is no
  waiting queue and no check that the thread that unlocks is the owner.
- A thread that locks a mutex it already holds waits for itself forever. No
  deadlock message appears, because a thread waiting on a mutex still counts
  as ready.
- A finished thread keeps its slot and stack until another thread joins it.
- `uthread_init` may be called again to change mode, but only from main and
  only when no other thread is alive.
- The stack is a fixed 64 KB with no guard page, so very deep recursion in a
  thread would overflow it without a clear error.

## Sources

The library, the tests and the benchmark were written from scratch. Only these
were used for them:

- The course textbook, chapter on threads: the idea of user-level threads
  and the many-to-one model.
- Linux man pages: `getcontext(3)`, `makecontext(3)`, `swapcontext(3)`,
  `setitimer(2)`, `sigaction(2)`, `sigprocmask(2)`.
- Linux man pages for the tests and the benchmark only: `pthread_create(3)`,
  `pthread_join(3)`, `pthread_setaffinity_np(3)`, `pthread_barrier_wait(3)`,
  `sched_yield(2)`, `clock_gettime(2)`, `getrusage(2)`, `sleep(3)`.

For the visualizer, these pages describe what it calls:

- Linux man pages: `isatty(3)`, `snprintf(3)`, `strftime(3)`, and the thread,
  timing and sleeping pages above.
- MDN Web Docs: SVG, `requestAnimationFrame` and `IntersectionObserver`.

## Which member wrote which part

The work was divided equally between the two members.

| Member | Part |
|---|---|
| Shehroz Riaz | Library core in `uthread.h` and `uthread.c`: the thread control block and thread table, `uthread_create`, `uthread_yield`, `uthread_exit`, `uthread_join`, `uthread_self`, the round-robin scheduler (`pick_next`, `schedule`), context switching with `ucontext`, and the `wrapper` function. Tests `test_basic.c` and `test_edge.c`, and the `Makefile`. |
| Aliyan Zulfiqar | Preemption and comparison: the timer and signal parts of `uthread.c` (`uthread_init`, `on_tick`, `lock`, `unlock`) and the mutex extension. Tests `test_preempt.c`, `test_blocking.c` and `test_race.c`, the benchmark `bench.c`, `run_all.sh`, and the charts. |
| Both | The visualizer (`visual.c` and `visualizer/`). `README.md`, `EXPLAIN.md` and the report, each member writing the parts about their own code. |
