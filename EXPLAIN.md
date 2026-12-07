# EXPLAIN.md

Plain notes for the viva. Line numbers refer to the files as submitted.

## 1. The idea in one paragraph

The kernel sees one thread only. Inside it, the library keeps a table of 64
thread control blocks (TCBs). Each uthread has its own 64 KB stack and a saved
CPU context (`ucontext_t`). Switching threads means saving the registers of the
running thread and loading the registers of another one with `swapcontext`.
This is the many-to-one model: many user threads on one kernel thread. A
virtual timer sends `SIGVTALRM` every 10 ms and the signal handler calls the
scheduler, which gives preemption.

## 2. Data (uthread.c)

| Line | Item | Meaning |
|---|---|---|
| 9 | `enum state` | FREE (slot unused), READY (can run), RUNNING (on the CPU now), WAITING (blocked in join), FINISHED (ended, not joined yet) |
| 11-19 | `struct tcb` | `id`, saved context `ctx`, `stack` pointer, `state`, `wait_for` (tid this thread is joining), and the start function `fn` with its `arg` |
| 21 | `table` | the fixed table of `MAX_THREADS` TCBs; slot 0 is main |
| 22 | `current` | tid of the thread that is running now |
| 23 | `switches` | number of context switches so far |
| 24 | `alarm_set` | a signal set that contains only `SIGVTALRM` |

State changes:

```
FREE --create--> READY --picked--> RUNNING --yield or timer--> READY
RUNNING --join on a live thread--> WAITING --that thread exits--> READY
RUNNING --exit or function returns--> FINISHED --joined--> FREE
```

## 3. Every function in uthread.c

### lock (line 26)
Blocks `SIGVTALRM` with `sigprocmask`. While it is blocked the timer cannot
interrupt us, so the thread table cannot be changed half way. It is the
library's "critical section begin".

### unlock (line 31)
Unblocks `SIGVTALRM` again. If a tick arrived while it was blocked, the kernel
delivers it right after this call.

### pick_next (line 36)
Round-robin choice. It starts at the slot after `current`, walks around the
table once and returns the first READY thread. The walk ends on `current`
itself, so a thread that yields alone gets picked again. Returns -1 if nothing
is READY.

### schedule (line 48)
The scheduler. It asks `pick_next` for a thread, marks it RUNNING and calls
`swapcontext`, which saves the old thread's registers into its TCB and loads
the new thread's registers. If the choice is the same thread it just returns.
If nothing is READY it ends the program (normal end if the last thread
finished, error message if every thread is waiting). It is always called with
the signal blocked.

### on_tick (line 67)
The `SIGVTALRM` handler. It marks the running thread READY and calls
`schedule`. This is the whole preemption mechanism: the thread did not ask to
stop, the timer forced it. The kernel blocks `SIGVTALRM` while a handler runs,
so the rule "schedule runs with the signal blocked" still holds.

### wrapper (line 74)
The first function every new thread runs. It unblocks the signal (a new thread
starts with it blocked), calls the user's function, and then calls
`uthread_exit`. Because of this a function that simply returns still exits
cleanly.

### uthread_init (line 81)
Sets up the library. It clears the table, makes main thread 0 in state
RUNNING, installs the `SIGVTALRM` handler with `sigaction` and starts the timer
with `setitimer(ITIMER_VIRTUAL)`. With `preempt_on = 0` the signal is ignored
and the timer is stopped, which gives pure cooperative mode. A quantum of 0 or
less means the default of 10 ms. It may be called again from main to change
mode, but only when no other thread is alive.

### uthread_create (line 122)
Finds the first FREE slot from 1 upward, allocates a 64 KB stack with
`malloc`, and builds a context with `getcontext` and `makecontext` that will
start in `wrapper` on that stack. The thread is marked READY and its tid is
returned. Returns -1 if the table is full or `malloc` fails. It does not
switch to the new thread.

### uthread_yield (line 156)
The running thread gives up the CPU by choice. It marks itself READY and calls
`schedule`. When it is picked again it continues after `schedule` and unblocks
the signal.

### uthread_exit (line 164)
Marks the running thread FINISHED, makes every thread that was joining it
READY, and calls `schedule`. A FINISHED thread is never picked again, so this
call never returns. The stack is not freed here because the thread is still
standing on it.

### uthread_join (line 177)
Waits for thread `tid` to end. Bad tids (out of range, itself, FREE slot)
return -1. If the target is still alive the caller becomes WAITING and another
thread runs. When the target is FINISHED the caller frees the target's stack
and marks the slot FREE so it can be reused, then returns 0. So the stack is
always freed by a different thread, never by the thread running on it.

### uthread_self (line 199)
Returns `current`, the tid of the caller.

### uthread_switches (line 204)
Returns the context switch counter. It is a small helper for the tests and the
benchmark and is not part of the required API.

### uthread_mutex_lock (line 209)
Takes a lock that is just an `int` (0 = free, 1 = held). With the signal
blocked it looks at the int. While it is held by someone else, the caller
marks itself READY and calls `schedule` so another thread can run, then looks
again. When it is free the caller sets it to 1. Checking and setting cannot be
interrupted because the signal is blocked, so two threads can never both take
the lock. This is an extension, used by `test_race`.

### uthread_mutex_unlock (line 220)
Sets the int back to 0 with the signal blocked. A thread waiting in
`uthread_mutex_lock` will see it free the next time it runs.

## 4. Helper functions in the tests and the benchmark

| Function | File | What it does |
|---|---|---|
| `check` | all tests | prints PASS or FAIL with a label and counts failures; the program exit code is 1 if anything failed |
| `worker` | test_basic.c | prints a step, records its number in `order`, yields; ends with `uthread_exit` |
| `say` | test_preempt.c | prints one line with `snprintf` + `write`. `printf` is not used inside preempted threads (see question 7) |
| `worker` | test_preempt.c | 8 chunks of busy counting with no yield; at the end it notes how far the other threads were |
| `run` | test_preempt.c | starts the 3 workers with preemption on or off and returns the switch count |
| `nothing`, `set_flag`, `summer` | test_edge.c | empty thread, thread that returns without exit, thread that adds 1..400000000 |
| `adder` | test_race.c | reads the shared counter, wastes a little time, writes back counter + 1, 300,000 times; takes the mutex around that if `use_mutex` is set |
| `run` | test_race.c | starts 3 adders with a 1 ms quantum, with or without the mutex, and returns the final counter |
| `sleeper`, `quick` | test_blocking.c | thread that calls `sleep(2)`, thread that does a short busy loop; both note start and end time |
| `now` | test_blocking.c, bench.c | current time in seconds from `clock_gettime(CLOCK_MONOTONIC)` |
| `average` | bench.c | runs one measurement 5 times and returns the mean |
| `report` | bench.c | prints one table row and writes the same row to `results/bench.csv` |
| `u_create`, `p_create` | bench.c | create and join N empty threads, in batches of 63 so the uthread table is never full; the same batches are used for pthreads so the comparison is fair |
| `u_switch` | bench.c | two uthreads call `uthread_yield` 1,000,000 times each; time divided by the switch counter |
| `p_switch` | bench.c | two pthreads pinned to CPU 0 call `sched_yield` 200,000 times each; time divided by the number of calls. Pinning forces a real kernel switch |
| `count_kernel_switches` | bench.c | reads the kernel's context switch counters with `getrusage` to show the pthread yields really switched |
| `u_work`, `u_cpu`, `p_cpu` | bench.c | a fixed amount of arithmetic split over 1, 2 or 4 threads, wall-clock time |

## 5. Eight likely viva questions

**1. What is the many-to-one model and what is its main weakness?**
Many user threads are mapped to one kernel thread. The kernel schedules only
that one thread, so (a) a blocking system call in any uthread stops all of
them, and (b) they can never run on two cores at once. `test_blocking` shows
(a) and benchmark C shows (b).

**2. What exactly happens in a context switch here?**
`swapcontext(&old, &new)` at uthread.c line 64 saves the registers, stack
pointer, program counter and signal mask of the running thread into its TCB,
then loads the same things from the next thread's TCB. Execution continues
where that thread last stopped. No kernel scheduler is involved.

**3. How does preemption work?**
`setitimer(ITIMER_VIRTUAL)` makes the kernel send `SIGVTALRM` every quantum of
CPU time. The handler `on_tick` marks the running thread READY and calls
`schedule`. The kernel saved the interrupted thread's full register state on
that thread's own stack, so when it is picked again it returns from the
handler and continues as if nothing happened.

**4. Why do you block the signal with sigprocmask?**
If a tick arrived while `uthread_create` or `uthread_exit` was half way
through changing the table, the scheduler would see a broken table (for
example a READY thread with no context yet). Blocking `SIGVTALRM` makes those
sections atomic with respect to the timer. It is the user-level version of
disabling interrupts.

**5. Why ITIMER_VIRTUAL and not ITIMER_REAL?**
The virtual timer counts only CPU time used by the process in user mode. A
quantum then means "10 ms of real work", and no ticks arrive while the process
is asleep or blocked. `ITIMER_REAL` with `SIGALRM` would also work but would
interrupt blocking calls like `sleep`.

**6. Why can a thread not free its own stack, and who frees it?**
The thread is still executing on that stack when it calls `uthread_exit`.
Freeing it there would be use-after-free. The stack is freed later in
`uthread_join` (line 191), which always runs on a different thread's stack.
A finished thread that nobody joins keeps its slot and stack, like an
unjoined pthread.

**7. Is it safe to call printf or malloc in a preempted thread?**
Not in general. The timer can stop thread A in the middle of `malloc` or
`printf` and thread B can then enter the same function while its internal data
is half updated. The library protects its own table, but not the C library.
That is why the busy threads in `test_preempt` print with `write`, which is a
single system call. The same problem for the user's own shared data is shown
by `test_race` and solved there with `uthread_mutex_lock`.

**8. What did the benchmark show, and why is uthread_yield not faster than sched_yield?**
Creating a uthread was many times cheaper than a pthread (8 to 15 times in
the saved run), because it is only a `malloc` and a `makecontext`, with no
kernel thread to build. A CPU-bound job got no real speedup from more
uthreads (one kernel thread means one core) while pthreads scaled with the
cores. The surprise is the switch cost: one `uthread_yield` cost more than
one `sched_yield` (1.6 times in the saved run, and between 1.6 and 2.6 times
over all the runs made). The reason is system calls. Each yield makes three: `lock`, the signal mask save and restore
inside glibc's `swapcontext`, and `unlock`. `sched_yield` makes one. With the
two `sigprocmask` calls in `lock` and `unlock` removed as an experiment, the
uthread switch dropped to about the same cost as `sched_yield`. So the
textbook claim "user-level switches are cheap" holds only if the switch
avoids the kernel, and `ucontext` does not. A hand-written assembly switch
would avoid it.

Extra, if asked: **Why does test_race lose updates, and how does the mutex
fix it?** `counter = counter + 1` is three steps: read, add, write. The timer
can stop thread A after the read. Other threads then add to the counter, but
when A runs again it writes its old value plus 1 and wipes out their work.
That is a race condition, and the part between read and write is the critical
section. The mutex lets only one thread be inside it at a time, so the total
is exact. The cost is speed: every lock and unlock blocks and unblocks the
signal.

Extra, if asked: **Why does a thread waiting for the mutex yield in a loop
and not sleep?** It keeps the library small: no new thread state and no
waiting queue. The waiting thread gives the CPU away at once, so it does not
burn its whole quantum. A fuller library would add a BLOCKED state and wake
one waiter in unlock.

Extra, if asked: **Why the wrapper function?** `makecontext` needs a function
to start in. If the user's function returned straight into nothing the
program would crash or end. The wrapper calls `uthread_exit` after the user's
function returns.

## 6. The visualizer (visual.c and visualizer/index.html)

`visual.c` uses only the public library API, so the library itself is not
changed by it.

| Function | What it does |
|---|---|
| `now_ms` | milliseconds since the start of the current scenario, from `clock_gettime(CLOCK_MONOTONIC)` |
| `mark` | called by a thread every 50 us; if less than 1.5 ms passed since its last mark it extends the current run segment, otherwise it starts a new one. A gap means the thread was switched out |
| `spin` | about 50 us of busy work |
| `worker` | 6000 units of work, marking after each; in the blocking scenarios thread 1 calls `sleep(1)` a quarter of the way through and records when the sleep started and ended |
| `draw_track` | prints one thread's row in the terminal: for each of 44 columns it looks at the middle of that time slice and prints `z` (asleep), a block (inside a segment), `.` (waiting) or a space (finished), then the first-turn and finish times. Colour codes are used only if `isatty(1)` |
| `draw` | prints the three rows, then the total time and switch count. For preemptive runs without sleep the rows cover only nine quanta |
| `scenario` | runs the three workers as cooperative uthreads, preemptive uthreads or pthreads, calls `draw`, then writes their segments as one JSON object |
| `write_track` | writes one thread's segments and sleep time |
| `main` | reads up to two quantum values from the command line (default 10 and 2, allowed 1 to 100), prints the legend, runs the six scenarios and saves `visualizer/trace.js`. The first value is also used for the blocking uthreads run |

Each thread writes only into its own arrays, with no `malloc` and no
`printf`, so the recording is safe under preemption. Only main prints, after
the threads have finished. `index.html` loads `trace.js`. At every frame
it works out each thread's state at the playhead from the segments
(`stateAt`: inside the sleep span is BLOCKED, inside a segment is RUNNING,
after the last segment is FINISHED, otherwise READY) and moves the thread's
square to that box. The ready queue is ordered by when each thread last left
the CPU, which is the round-robin order. When a thread's state changes the
matching arrow lights up (`arrowFor`). The quantum bar (`showQuantum`) is
the time since the running thread's current segment started, out of the
quantum. `jump` moves the playhead to the next or previous event so a switch
can be shown one step at a time. The timeline bars and the CPU time rows are
drawn from the same segments.

The rest of the page is built from the same segments too:

| Function in `index.html` | What it does |
|---|---|
| `buildStops` | the times at which something happens; events less than 0.6 ms apart count as one step |
| `buildPlan` | gives each step its time on screen: 1.6 s, or 3.5 s for a gap over 100 ms; four or more ordinary steps in a row are skipped in 3 s (`isKeyStop` keeps the start, the sleep, the finishes and the end) |
| `narrate` | writes the sentence above the diagram from the latest events |
| `drawTape` | makes the grid at the top. The total CPU time and idle time are divided into 180 equal units, one per square |
| `unitTimes` | walks one thread's segments and notes the time at which it has collected each whole unit; the squares are sorted by that time |
| `quietSpans` | finds the gaps over 1.5 ms in which no thread ran; these become the grey squares |
| `updateTape` | shows every square whose time has passed the playhead |
| `showTip`, `hideTip` | show and hide the small card next to the square under the mouse |
| `buildCards` | makes the event cards: first timer switch, the `sleep(1)`, each thread finishing and the total time |
| `updateStack` | shows the cards that are due, stacked or as a list |
| `drawRail` | draws the line beside the list of runs, with its curve at the selected one |
| `drawLane`, `drawAxis`, `addHatch` | draw one thread's row, the time axis and the stripes for sleep; used by both timelines |
| `drawCompare` | draws the blocking runs with uthreads and pthreads on one time scale and marks when T2 finished |
| `buildResults` | fills the table: the start of a thread's first segment is its response time, the end of its last segment is its turnaround time (all threads are created at time 0) |
| `watch` | selects a run and scrolls to the diagram; used by the buttons and the table rows |
| `shortName` | the name in the run list and the table; for the two preemptive runs it is made from the recorded quantum |
| `runIndex`, `finishedAt` | find a run by its id, and the time a thread finished |

Likely question: **Is the animation real or made up?** It is real. Every bar
is a time span measured while the library ran. Run `./visual` again in front
of the examiner (or `./visual 20 5` to use other quanta), reload the page
and it shows the new run, with slightly different
timings each time.

## 7. Three small changes an examiner might ask for

Each of these was applied, built and run once in Ubuntu, then reverted. After
any edit run `make` and then the test named below.

### Change 1: change the time quantum

- Default for every program that passes 0: `uthread.h` line 6
  `#define DEFAULT_QUANTUM_MS 10` -> change `10` to the new value, for example
  `50`.
- Only for the preemption test: `test_preempt.c` line 53
  `uthread_init(preempt_on, 10);` -> change `10`.

Effect to show: run `./test_preempt`. A larger quantum gives fewer context
switches and longer runs of the same thread in the output; a smaller one gives
more switches. Measured: quantum 10 gave 84 switches in run 1, quantum 50 gave
18.

### Change 2: change the scheduling order

Edit `uthread.c` line 41 inside `pick_next`.

- Reverse round-robin (walk the table backwards):
  `int c = (current + i) % MAX_THREADS;` ->
  `int c = (current - i + MAX_THREADS) % MAX_THREADS;`
- Lowest tid first (a simple fixed priority): replace line 41 with
  `int c = i % MAX_THREADS;`

Effect to show: run `./test_basic`. The printed run order changes from
`1 2 3 1 2 3 1 2 3` to `3 2 1 3 2 1 3 2 1` for the reverse version and to
`1 1 1 2 2 2 3 3 3` for lowest tid first (thread 1 yields but is still the
lowest READY tid, so it is picked again). In both cases the round-robin order
check reports FAIL, which is expected because the order is no longer
round-robin forward. Lowest tid first can starve high tids, which is a good
point to mention.

### Change 3: change the thread limit or the stack size

- Thread limit: `uthread.h` line 4 `#define MAX_THREADS 64` -> for example
  `128`.
- Stack size: `uthread.h` line 5 `#define STACK_SIZE (64 * 1024)` -> for
  example `(128 * 1024)`.

Effect to show: run `./test_edge`. Case 3 prints
`asked for 129 threads, got 127` and still passes because the test uses
`MAX_THREADS` and does not hard-code 64.

### Bonus: turn preemption off in any program

Change the first argument of `uthread_init` from `1` to `0`, for example
`test_blocking.c` line 82 or `test_edge.c` line 106.
