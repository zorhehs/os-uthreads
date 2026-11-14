#include <stdio.h>
#include "uthread.h"

#define SUM_TO 400000000L

static int fails;
static int flag;
static volatile long sums[3];

static void check(const char *name, int ok)
{
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok)
        fails++;
}

static void nothing(void *arg)
{
    (void)arg;
}

static void set_flag(void *arg)
{
    (void)arg;
    flag = 1;
}

static void summer(void *arg)
{
    int k = *(int *)arg;
    volatile long total = 0;
    long i;

    for (i = 1; i <= SUM_TO; i++)
        total += i;
    sums[k] = total;
}

int main(void)
{
    int tids[MAX_THREADS + 1];
    int nums[3];
    int i, made, tid, ok;
    long want = SUM_TO * (SUM_TO + 1) / 2;

    printf("TEST EDGE: edge cases\n");

    printf("\nCase 1: no threads created\n");
    uthread_init(0, 0);
    check("self is 0 and no switch happened",
          uthread_self() == 0 && uthread_switches() == 0);

    printf("\nCase 2: yield with only main\n");
    uthread_yield();
    uthread_yield();
    check("yield returns to main and no switch happened",
          uthread_self() == 0 && uthread_switches() == 0);

    printf("\nCase 3: more than MAX_THREADS (%d)\n", MAX_THREADS);
    made = 0;
    for (i = 0; i < MAX_THREADS + 1; i++) {
        tids[i] = uthread_create(nothing, NULL);
        if (tids[i] != -1)
            made++;
    }
    printf("  asked for %d threads, got %d\n", MAX_THREADS + 1, made);
    check("exactly MAX_THREADS - 1 creates succeed (main uses one slot)",
          made == MAX_THREADS - 1);
    check("the extra creates return -1",
          tids[MAX_THREADS - 1] == -1 && tids[MAX_THREADS] == -1);
    ok = 1;
    for (i = 0; i < made; i++) {
        if (uthread_join(tids[i]) != 0)
            ok = 0;
    }
    check("all of them can be joined", ok);
    tid = uthread_create(nothing, NULL);
    check("a freed slot is reused by the next create", tid == 1);
    uthread_join(tid);

    printf("\nCase 4: function returns without calling uthread_exit\n");
    flag = 0;
    tid = uthread_create(set_flag, NULL);
    ok = (uthread_join(tid) == 0);
    check("thread ran, ended cleanly and join returned 0", ok && flag == 1);

    printf("\nCase 5: join on an invalid tid\n");
    check("join(-1) returns -1", uthread_join(-1) == -1);
    check("join(MAX_THREADS) returns -1", uthread_join(MAX_THREADS) == -1);
    check("join(9999) returns -1", uthread_join(9999) == -1);
    check("join on a tid that was never created returns -1",
          uthread_join(40) == -1);
    check("join on itself returns -1", uthread_join(uthread_self()) == -1);

    printf("\nCase 6: join on an already finished thread\n");
    flag = 0;
    tid = uthread_create(set_flag, NULL);
    uthread_yield();
    check("thread already finished before join", flag == 1);
    check("join on the finished thread returns 0 at once",
          uthread_join(tid) == 0);
    check("a second join on the same tid returns -1",
          uthread_join(tid) == -1);

    printf("\nCase 7: 1 ms quantum, 3 busy threads\n");
    uthread_init(1, 1);
    for (i = 0; i < 3; i++) {
        nums[i] = i;
        tids[i] = uthread_create(summer, &nums[i]);
    }
    for (i = 0; i < 3; i++)
        uthread_join(tids[i]);
    printf("  context switches: %ld\n", uthread_switches());
    check("all three sums are correct after many preemptions",
          sums[0] == want && sums[1] == want && sums[2] == want);
    check("more than 100 switches happened", uthread_switches() > 100);
    uthread_init(0, 0);

    printf("\nRESULT test_edge: %s\n", fails ? "FAIL" : "PASS");
    return fails != 0;
}
