#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <ucontext.h>
#include "uthread.h"

enum state { FREE, READY, RUNNING, WAITING, FINISHED };

struct tcb {
    int id;
    ucontext_t ctx;
    char *stack;
    enum state state;
    int wait_for;
    void (*fn)(void *);
    void *arg;
};

static struct tcb table[MAX_THREADS];
static int current;
static long switches;
static sigset_t alarm_set;

static void lock(void)
{
    sigprocmask(SIG_BLOCK, &alarm_set, NULL);
}

static void unlock(void)
{
    sigprocmask(SIG_UNBLOCK, &alarm_set, NULL);
}

static int pick_next(void)
{
    int i;

    for (i = 1; i <= MAX_THREADS; i++) {
        int c = (current + i) % MAX_THREADS;
        if (table[c].state == READY)
            return c;
    }
    return -1;
}

static void schedule(void)
{
    int prev = current;
    int next = pick_next();

    if (next == -1) {
        if (table[prev].state == FINISHED)
            exit(0);
        fprintf(stderr, "uthread: deadlock, no thread is ready\n");
        exit(1);
    }
    table[next].state = RUNNING;
    if (next == prev)
        return;
    current = next;
    switches++;
    swapcontext(&table[prev].ctx, &table[next].ctx);
}

static void on_tick(int sig)
{
    (void)sig;
    table[current].state = READY;
    schedule();
}

static void wrapper(void)
{
    unlock();
    table[current].fn(table[current].arg);
    uthread_exit();
}

void uthread_init(int preempt_on, int quantum_ms)
{
    struct sigaction sa;
    struct itimerval tv;
    int i;

    if (quantum_ms <= 0)
        quantum_ms = DEFAULT_QUANTUM_MS;

    sigemptyset(&alarm_set);
    sigaddset(&alarm_set, SIGVTALRM);
    lock();

    for (i = 0; i < MAX_THREADS; i++) {
        free(table[i].stack);
        table[i].stack = NULL;
        table[i].id = i;
        table[i].state = FREE;
        table[i].wait_for = -1;
    }
    table[0].state = RUNNING;
    current = 0;
    switches = 0;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = preempt_on ? on_tick : SIG_IGN;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGVTALRM, &sa, NULL);

    memset(&tv, 0, sizeof(tv));
    if (preempt_on) {
        tv.it_value.tv_sec = quantum_ms / 1000;
        tv.it_value.tv_usec = (quantum_ms % 1000) * 1000;
        tv.it_interval = tv.it_value;
    }
    setitimer(ITIMER_VIRTUAL, &tv, NULL);

    unlock();
}

int uthread_create(void (*fn)(void *), void *arg)
{
    struct tcb *t = NULL;
    int i;

    lock();
    for (i = 1; i < MAX_THREADS; i++) {
        if (table[i].state == FREE) {
            t = &table[i];
            break;
        }
    }
    if (t == NULL) {
        unlock();
        return -1;
    }
    t->stack = malloc(STACK_SIZE);
    if (t->stack == NULL) {
        unlock();
        return -1;
    }
    getcontext(&t->ctx);
    t->ctx.uc_stack.ss_sp = t->stack;
    t->ctx.uc_stack.ss_size = STACK_SIZE;
    t->ctx.uc_link = NULL;
    makecontext(&t->ctx, wrapper, 0);
    t->fn = fn;
    t->arg = arg;
    t->wait_for = -1;
    t->state = READY;
    unlock();
    return t->id;
}

void uthread_yield(void)
{
    lock();
    table[current].state = READY;
    schedule();
    unlock();
}

void uthread_exit(void)
{
    int i;

    lock();
    table[current].state = FINISHED;
    for (i = 0; i < MAX_THREADS; i++) {
        if (table[i].state == WAITING && table[i].wait_for == current)
            table[i].state = READY;
    }
    schedule();
}

int uthread_join(int tid)
{
    lock();
    if (tid < 0 || tid >= MAX_THREADS || tid == current ||
        table[tid].state == FREE) {
        unlock();
        return -1;
    }
    if (table[tid].state != FINISHED) {
        table[current].state = WAITING;
        table[current].wait_for = tid;
        schedule();
    }
    if (table[tid].state == FINISHED) {
        free(table[tid].stack);
        table[tid].stack = NULL;
        table[tid].state = FREE;
    }
    unlock();
    return 0;
}

int uthread_self(void)
{
    return current;
}

long uthread_switches(void)
{
    return switches;
}

void uthread_mutex_lock(int *mutex)
{
    lock();
    while (*mutex) {
        table[current].state = READY;
        schedule();
    }
    *mutex = 1;
    unlock();
}

void uthread_mutex_unlock(int *mutex)
{
    lock();
    *mutex = 0;
    unlock();
}
