#define _GNU_SOURCE
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "uthread.h"

#define RUNS 5
#define BATCH (MAX_THREADS - 1)
#define U_YIELDS 1000000
#define P_YIELDS 200000
#define TOTAL_WORK 800000000L

static FILE *csv;
static long work_each;
static volatile long sink;
static pthread_barrier_t barrier;
static long kernel_switches;

static double now(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static double average(double (*measure)(int), int arg)
{
    double sum = 0;
    int i;

    for (i = 0; i < RUNS; i++)
        sum += measure(arg);
    return sum / RUNS;
}

static void report(const char *test, int param, double u, double p,
                   const char *unit)
{
    printf("  %-6d %14.3f %14.3f   %s\n", param, u, p, unit);
    fprintf(csv, "%s,%d,%.3f,%.3f,%s\n", test, param, u, p, unit);
}

static void u_nothing(void *arg)
{
    (void)arg;
}

static void *p_nothing(void *arg)
{
    return arg;
}

static double u_create(int n)
{
    int tids[BATCH];
    int made = 0;
    int i, batch;
    double start = now();

    while (made < n) {
        batch = n - made < BATCH ? n - made : BATCH;
        for (i = 0; i < batch; i++)
            tids[i] = uthread_create(u_nothing, NULL);
        for (i = 0; i < batch; i++)
            uthread_join(tids[i]);
        made += batch;
    }
    return (now() - start) * 1e3;
}

static double p_create(int n)
{
    pthread_t tids[BATCH];
    int made = 0;
    int i, batch;
    double start = now();

    while (made < n) {
        batch = n - made < BATCH ? n - made : BATCH;
        for (i = 0; i < batch; i++)
            pthread_create(&tids[i], NULL, p_nothing, NULL);
        for (i = 0; i < batch; i++)
            pthread_join(tids[i], NULL);
        made += batch;
    }
    return (now() - start) * 1e3;
}

static void u_yielder(void *arg)
{
    int i;

    (void)arg;
    for (i = 0; i < U_YIELDS; i++)
        uthread_yield();
}

static double u_switch(int unused)
{
    int a, b;
    double start, elapsed;

    (void)unused;
    uthread_init(0, 0);
    a = uthread_create(u_yielder, NULL);
    b = uthread_create(u_yielder, NULL);
    start = now();
    uthread_join(a);
    uthread_join(b);
    elapsed = now() - start;
    return elapsed * 1e9 / uthread_switches();
}

static void *p_yielder(void *arg)
{
    cpu_set_t one_cpu;
    int i;

    CPU_ZERO(&one_cpu);
    CPU_SET(0, &one_cpu);
    pthread_setaffinity_np(pthread_self(), sizeof(one_cpu), &one_cpu);
    pthread_barrier_wait(&barrier);
    for (i = 0; i < P_YIELDS; i++)
        sched_yield();
    return arg;
}

static long count_kernel_switches(void)
{
    struct rusage ru;

    getrusage(RUSAGE_SELF, &ru);
    return ru.ru_nvcsw + ru.ru_nivcsw;
}

static double p_switch(int unused)
{
    pthread_t a, b;
    long before;
    double start, elapsed;

    (void)unused;
    pthread_barrier_init(&barrier, NULL, 3);
    pthread_create(&a, NULL, p_yielder, NULL);
    pthread_create(&b, NULL, p_yielder, NULL);
    before = count_kernel_switches();
    start = now();
    pthread_barrier_wait(&barrier);
    pthread_join(a, NULL);
    pthread_join(b, NULL);
    elapsed = now() - start;
    kernel_switches = count_kernel_switches() - before;
    pthread_barrier_destroy(&barrier);
    return elapsed * 1e9 / (2.0 * P_YIELDS);
}

static void u_work(void *arg)
{
    unsigned long x = 1;
    long i;

    (void)arg;
    for (i = 0; i < work_each; i++)
        x = x * 1103515245UL + 12345UL;
    sink = sink + x;
}

static void *p_work(void *arg)
{
    u_work(arg);
    return NULL;
}

static double u_cpu(int threads)
{
    int tids[4];
    int i;
    double start;

    work_each = TOTAL_WORK / threads;
    start = now();
    for (i = 0; i < threads; i++)
        tids[i] = uthread_create(u_work, NULL);
    for (i = 0; i < threads; i++)
        uthread_join(tids[i]);
    return (now() - start) * 1e3;
}

static double p_cpu(int threads)
{
    pthread_t tids[4];
    int i;
    double start;

    work_each = TOTAL_WORK / threads;
    start = now();
    for (i = 0; i < threads; i++)
        pthread_create(&tids[i], NULL, p_work, NULL);
    for (i = 0; i < threads; i++)
        pthread_join(tids[i], NULL);
    return (now() - start) * 1e3;
}

int main(void)
{
    int sizes[3] = { 10, 100, 1000 };
    int splits[3] = { 1, 2, 4 };
    double u[3], p[3];
    int i;

    mkdir("results", 0755);
    csv = fopen("results/bench.csv", "w");
    if (csv == NULL) {
        perror("results/bench.csv");
        return 1;
    }
    fprintf(csv, "test,param,uthreads,pthreads,unit\n");

    printf("BENCHMARK: uthreads vs pthreads\n");
    printf("CPU cores on this machine: %ld\n", sysconf(_SC_NPROCESSORS_ONLN));
    printf("every number is the average of %d runs\n", RUNS);

    printf("\nA. create and finish N threads\n");
    printf("  %-6s %14s %14s\n", "N", "uthreads", "pthreads");
    uthread_init(0, 0);
    for (i = 0; i < 3; i++)
        u[i] = average(u_create, sizes[i]);
    for (i = 0; i < 3; i++)
        p[i] = average(p_create, sizes[i]);
    for (i = 0; i < 3; i++)
        report("create", sizes[i], u[i], p[i], "ms total");
    for (i = 0; i < 3; i++)
        report("create_per_thread", sizes[i], u[i] * 1e3 / sizes[i],
               p[i] * 1e3 / sizes[i], "us per thread");

    printf("\nB. cost of one context switch, 2 threads\n");
    printf("  %-6s %14s %14s\n", "", "uthread_yield", "sched_yield");
    u[0] = average(u_switch, 0);
    uthread_init(0, 0);
    p[0] = average(p_switch, 0);
    report("switch", 2, u[0], p[0], "ns per switch");
    printf("  kernel context switches in the last pthread run: %ld "
           "for %d sched_yield calls\n", kernel_switches, 2 * P_YIELDS);

    printf("\nC. CPU-bound job of %ld steps split over T threads\n",
           TOTAL_WORK);
    printf("  %-6s %14s %14s\n", "T", "uthreads", "pthreads");
    uthread_init(1, DEFAULT_QUANTUM_MS);
    for (i = 0; i < 3; i++)
        u[i] = average(u_cpu, splits[i]);
    uthread_init(0, 0);
    for (i = 0; i < 3; i++)
        p[i] = average(p_cpu, splits[i]);
    for (i = 0; i < 3; i++)
        report("cpu", splits[i], u[i], p[i], "ms wall clock");
    for (i = 0; i < 3; i++)
        report("cpu_speedup", splits[i], u[0] / u[i], p[0] / p[i],
               "times faster than T=1");

    fclose(csv);
    printf("\nsaved results/bench.csv\n");
    return 0;
}
