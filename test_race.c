#include <stdio.h>
#include "uthread.h"

#define THREADS 3
#define ROUNDS 300000
#define EXPECTED ((long)THREADS * ROUNDS)

static int fails;
static volatile long counter;
static int mutex;
static int use_mutex;

static void check(const char *name, int ok)
{
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok)
        fails++;
}

static void adder(void *arg)
{
    volatile int delay;
    long copy;
    int i;

    (void)arg;
    for (i = 0; i < ROUNDS; i++) {
        if (use_mutex)
            uthread_mutex_lock(&mutex);
        copy = counter;
        for (delay = 0; delay < 100; delay++)
            ;
        counter = copy + 1;
        if (use_mutex)
            uthread_mutex_unlock(&mutex);
    }
}

static long run(int with_mutex)
{
    int tids[THREADS];
    int i;

    use_mutex = with_mutex;
    counter = 0;
    mutex = 0;
    uthread_init(1, 1);
    for (i = 0; i < THREADS; i++)
        tids[i] = uthread_create(adder, NULL);
    for (i = 0; i < THREADS; i++)
        uthread_join(tids[i]);
    printf("  context switches: %ld\n", uthread_switches());
    uthread_init(0, 0);
    return counter;
}

int main(void)
{
    long total;

    printf("TEST RACE: %d threads add 1 to a shared counter %d times each\n",
           THREADS, ROUNDS);
    printf("preemption ON, quantum 1 ms, expected total %ld\n", EXPECTED);

    printf("\nRun 1: no mutex\n");
    total = run(0);
    printf("  total: %ld, lost updates: %ld\n", total, EXPECTED - total);
    check("without a mutex some updates are lost (race condition)",
          total < EXPECTED);

    printf("\nRun 2: with uthread_mutex_lock and uthread_mutex_unlock\n");
    total = run(1);
    printf("  total: %ld, lost updates: %ld\n", total, EXPECTED - total);
    check("with the mutex the total is exactly right", total == EXPECTED);

    printf("\nRESULT test_race: %s\n", fails ? "FAIL" : "PASS");
    return fails != 0;
}
