#include <stdio.h>
#include <unistd.h>
#include "uthread.h"

#define THREADS 3
#define CHUNKS 8
#define SPINS 100000000L

static int fails;
static volatile long count[THREADS + 1];
static long seen[THREADS + 1][THREADS + 1];

static void check(const char *name, int ok)
{
    printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok)
        fails++;
}

static void say(int id, int chunk)
{
    char buf[64];
    int n = snprintf(buf, sizeof(buf), "  thread %d finished chunk %d\n",
                     id, chunk);

    if (write(1, buf, n) < 0)
        return;
}

static void worker(void *arg)
{
    int id = *(int *)arg;
    int chunk, j;
    volatile long x = 0;
    long i;

    for (chunk = 1; chunk <= CHUNKS; chunk++) {
        for (i = 0; i < SPINS; i++)
            x++;
        count[id] = chunk;
        say(id, chunk);
    }
    for (j = 1; j <= THREADS; j++)
        seen[id][j] = count[j];
}

static long run(int preempt_on)
{
    int ids[THREADS + 1];
    int tids[THREADS + 1];
    int i;

    uthread_init(preempt_on, 10);
    for (i = 1; i <= THREADS; i++) {
        count[i] = 0;
        ids[i] = i;
        tids[i] = uthread_create(worker, &ids[i]);
    }
    for (i = 1; i <= THREADS; i++)
        uthread_join(tids[i]);
    return uthread_switches();
}

int main(void)
{
    long sw_on, sw_off;

    setvbuf(stdout, NULL, _IONBF, 0);
    printf("TEST PREEMPT: 3 busy threads, %d chunks each, no yield calls\n",
           CHUNKS);

    printf("\nRun 1: preemption ON, quantum 10 ms\n");
    sw_on = run(1);
    printf("when thread 1 ended: thread 2 had %ld chunks, thread 3 had %ld\n",
           seen[1][2], seen[1][3]);
    printf("context switches: %ld\n", sw_on);
    check("all threads finished all chunks",
          count[1] == CHUNKS && count[2] == CHUNKS && count[3] == CHUNKS);
    check("threads 2 and 3 made progress before thread 1 ended",
          seen[1][2] > 0 && seen[1][3] > 0);
    check("more switches than the 4 a cooperative run needs", sw_on > 4);

    printf("\nRun 2: preemption OFF (cooperative), same threads\n");
    sw_off = run(0);
    printf("when thread 1 ended: thread 2 had %ld chunks, thread 3 had %ld\n",
           seen[1][2], seen[1][3]);
    printf("context switches: %ld\n", sw_off);
    check("all threads finished all chunks",
          count[1] == CHUNKS && count[2] == CHUNKS && count[3] == CHUNKS);
    check("thread 1 ran to the end before 2 and 3 started",
          seen[1][2] == 0 && seen[1][3] == 0 && seen[2][3] == 0);
    check("only 4 switches: main to 1, 1 to 2, 2 to 3, 3 to main",
          sw_off == 4);

    printf("\nRESULT test_preempt: %s\n", fails ? "FAIL" : "PASS");
    return fails != 0;
}
