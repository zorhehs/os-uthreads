#include <pthread.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include "uthread.h"

#define SLEEP_SECONDS 2

static int fails;
static double t0;
static double start_at[3];
static double end_at[3];

static void check(const char *name, int ok)
{
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok)
        fails++;
}

static double now(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void sleeper(void *arg)
{
    (void)arg;
    start_at[0] = now() - t0;
    sleep(SLEEP_SECONDS);
    end_at[0] = now() - t0;
}

static void quick(void *arg)
{
    int k = *(int *)arg;
    volatile long x = 0;
    long i;

    start_at[k] = now() - t0;
    for (i = 0; i < 200000000L; i++)
        x++;
    end_at[k] = now() - t0;
}

static void *p_sleeper(void *arg)
{
    sleeper(arg);
    return NULL;
}

static void *p_quick(void *arg)
{
    quick(arg);
    return NULL;
}

static void show(double total)
{
    printf("  thread        started at   ended at\n");
    printf("  A sleep(%d)    %7.3f s   %7.3f s\n", SLEEP_SECONDS,
           start_at[0], end_at[0]);
    printf("  B quick work  %7.3f s   %7.3f s\n", start_at[1], end_at[1]);
    printf("  C quick work  %7.3f s   %7.3f s\n", start_at[2], end_at[2]);
    printf("  total time    %7.3f s\n", total);
}

int main(void)
{
    int nums[3] = { 0, 1, 2 };
    int tids[3];
    pthread_t pt[3];
    double total;
    int i;

    printf("TEST BLOCKING: one thread calls sleep(%d)\n", SLEEP_SECONDS);

    printf("\nPart 1: uthreads (many-to-one), preemption ON\n");
    uthread_init(1, 10);
    t0 = now();
    tids[0] = uthread_create(sleeper, &nums[0]);
    tids[1] = uthread_create(quick, &nums[1]);
    tids[2] = uthread_create(quick, &nums[2]);
    for (i = 0; i < 3; i++)
        uthread_join(tids[i]);
    total = now() - t0;
    uthread_init(0, 0);
    show(total);
    check("B and C could not start until the sleep ended",
          start_at[1] >= SLEEP_SECONDS - 0.1 &&
          start_at[2] >= SLEEP_SECONDS - 0.1);

    printf("\nPart 2: pthreads (one-to-one)\n");
    t0 = now();
    pthread_create(&pt[0], NULL, p_sleeper, &nums[0]);
    pthread_create(&pt[1], NULL, p_quick, &nums[1]);
    pthread_create(&pt[2], NULL, p_quick, &nums[2]);
    for (i = 0; i < 3; i++)
        pthread_join(pt[i], NULL);
    total = now() - t0;
    show(total);
    check("B and C started and ended while A was still sleeping",
          start_at[1] < 0.5 && start_at[2] < 0.5 &&
          end_at[1] < end_at[0] && end_at[2] < end_at[0]);

    printf("\nRESULT test_blocking: %s\n", fails ? "FAIL" : "PASS");
    return fails != 0;
}
