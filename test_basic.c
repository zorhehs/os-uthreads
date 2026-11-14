#include <stdio.h>
#include "uthread.h"

#define THREADS 3
#define STEPS 3

static int fails;
static int order[THREADS * STEPS];
static int order_n;
static int done[THREADS];
static int self_ok[THREADS];
static int ran_after_exit;
static int tids[THREADS];

static void check(const char *name, int ok)
{
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok)
        fails++;
}

static void worker(void *arg)
{
    int k = *(int *)arg;
    int step;

    self_ok[k] = (uthread_self() == tids[k]);
    for (step = 1; step <= STEPS; step++) {
        printf("  thread %d (tid %d) step %d\n", k + 1, uthread_self(), step);
        order[order_n++] = k + 1;
        uthread_yield();
    }
    done[k] = 1;
    uthread_exit();
    ran_after_exit = 1;
}

int main(void)
{
    int nums[THREADS];
    int i, ok;

    printf("TEST BASIC: create, yield, exit, join (cooperative mode)\n");
    uthread_init(0, 0);

    for (i = 0; i < THREADS; i++) {
        nums[i] = i;
        tids[i] = uthread_create(worker, &nums[i]);
        printf("created thread %d with tid %d\n", i + 1, tids[i]);
    }
    check("create returns tids 1, 2, 3",
          tids[0] == 1 && tids[1] == 2 && tids[2] == 3);
    check("main is thread 0", uthread_self() == 0);
    check("no thread runs before main gives up the CPU", order_n == 0);

    ok = (uthread_join(tids[0]) == 0);
    check("join on thread 1 returns 0", ok);
    check("join returned only after thread 1 ended", done[0] == 1);

    ok = 1;
    for (i = 1; i < THREADS; i++) {
        if (uthread_join(tids[i]) != 0 || done[i] != 1)
            ok = 0;
    }
    check("join on threads 2 and 3 returns after they ended", ok);

    printf("run order:");
    for (i = 0; i < order_n; i++)
        printf(" %d", order[i]);
    printf("\n");

    ok = (order_n == THREADS * STEPS);
    for (i = 0; i < order_n; i++) {
        if (order[i] != i % THREADS + 1)
            ok = 0;
    }
    check("round-robin order is 1 2 3 1 2 3 1 2 3", ok);
    check("uthread_self is correct inside every thread",
          self_ok[0] && self_ok[1] && self_ok[2]);
    check("code after uthread_exit never runs", ran_after_exit == 0);
    printf("context switches: %ld\n", uthread_switches());

    printf("RESULT test_basic: %s\n", fails ? "FAIL" : "PASS");
    return fails != 0;
}
