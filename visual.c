#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "uthread.h"

#define WORKERS 3
#define MAX_SEGS 4000
#define UNITS 6000
#define UNIT_SPINS 60000L
#define GAP_MS 1.5
#define BAR 44

enum mode { COOPERATIVE, PREEMPTIVE, PTHREADS };

struct track {
    double start[MAX_SEGS];
    double end[MAX_SEGS];
    int count;
    double sleep_start;
    double sleep_end;
};

static struct track tracks[WORKERS];
static int sleeper_on;
static double t0;
static FILE *out;
static int scenarios_written;

static double now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6 - t0;
}

static void mark(struct track *t)
{
    double n = now_ms();

    if (t->count > 0 && n - t->end[t->count - 1] < GAP_MS) {
        t->end[t->count - 1] = n;
    } else if (t->count < MAX_SEGS) {
        t->start[t->count] = n;
        t->end[t->count] = n;
        t->count++;
    }
}

static void spin(void)
{
    volatile long x = 0;
    long i;

    for (i = 0; i < UNIT_SPINS; i++)
        x++;
}

static void worker(void *arg)
{
    int k = *(int *)arg;
    struct track *t = &tracks[k];
    int i;

    mark(t);
    for (i = 0; i < UNITS; i++) {
        if (sleeper_on && k == 0 && i == UNITS / 4) {
            t->sleep_start = now_ms();
            sleep(1);
            t->sleep_end = now_ms();
            mark(t);
        }
        spin();
        mark(t);
    }
}

static void *p_worker(void *arg)
{
    worker(arg);
    return NULL;
}

static void write_track(int k)
{
    struct track *t = &tracks[k];
    int i;

    fprintf(out, "%s\n      {\"name\":\"T%d\",\"sleep\":", k ? "," : "", k + 1);
    if (t->sleep_end > 0)
        fprintf(out, "[%.3f,%.3f]", t->sleep_start, t->sleep_end);
    else
        fprintf(out, "null");
    fprintf(out, ",\"segs\":[");
    for (i = 0; i < t->count; i++)
        fprintf(out, "%s[%.3f,%.3f]", i ? "," : "", t->start[i], t->end[i]);
    fprintf(out, "]}");
}

static void draw_track(int k, double span)
{
    static const int colour[WORKERS] = { 31, 33, 36 };
    struct track *t = &tracks[k];
    int tty = isatty(1);
    int c;
    int i = 0;

    printf("  T%d ", k + 1);
    for (c = 0; c < BAR; c++) {
        double at = (c + 0.5) * span / BAR;

        while (i < t->count && t->end[i] < at)
            i++;
        if (at >= t->sleep_start && at < t->sleep_end)
            printf("z");
        else if (i == t->count)
            printf(" ");
        else if (at < t->start[i])
            printf(".");
        else if (tty)
            printf("\033[%dm█\033[0m", colour[k]);
        else
            printf("█");
    }
    printf("  first %4.0f  done %4.0f\n", t->start[0], t->end[t->count - 1]);
}

static void draw(double span, double total, long switches)
{
    int i;

    for (i = 0; i < WORKERS; i++)
        draw_track(i, span);
    if (span < total)
        printf("  only the first %.0f ms are drawn\n", span);
    printf("  all done in %.0f ms, ", total);
    if (switches >= 0)
        printf("%ld thread switches\n", switches);
    else
        printf("switching done by the kernel\n");
}

static void scenario(const char *id, const char *title, const char *note,
                     enum mode mode, int quantum, int sleeper)
{
    struct timespec ts;
    int nums[WORKERS];
    int tids[WORKERS];
    pthread_t pt[WORKERS];
    long switches = -1;
    double total;
    int i;

    printf("\n%s\n", title);
    for (i = 0; i < WORKERS; i++) {
        tracks[i].count = 0;
        tracks[i].sleep_start = 0;
        tracks[i].sleep_end = 0;
        nums[i] = i;
    }
    sleeper_on = sleeper;
    t0 = 0;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    t0 = ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;

    if (mode == PTHREADS) {
        for (i = 0; i < WORKERS; i++)
            pthread_create(&pt[i], NULL, p_worker, &nums[i]);
        for (i = 0; i < WORKERS; i++)
            pthread_join(pt[i], NULL);
    } else {
        uthread_init(mode == PREEMPTIVE, quantum);
        for (i = 0; i < WORKERS; i++)
            tids[i] = uthread_create(worker, &nums[i]);
        for (i = 0; i < WORKERS; i++)
            uthread_join(tids[i]);
        switches = uthread_switches();
        uthread_init(0, 0);
    }
    total = now_ms();
    draw(mode == PREEMPTIVE && !sleeper && quantum * 9 < total ? quantum * 9 : total,
         total, switches);

    fprintf(out, "%s\n  {\"id\":\"%s\",\"title\":\"%s\",\"note\":\"%s\",",
            scenarios_written ? "," : "", id, title, note);
    fprintf(out, "\"mode\":\"%s\",\"quantum\":%d,\"total\":%.3f,\"switches\":",
            mode == PTHREADS ? "pthreads" :
            mode == PREEMPTIVE ? "preemptive" : "cooperative",
            mode == PREEMPTIVE ? quantum : 0, total);
    if (switches >= 0)
        fprintf(out, "%ld", switches);
    else
        fprintf(out, "null");
    fprintf(out, ",\n    \"threads\":[");
    for (i = 0; i < WORKERS; i++)
        write_track(i);
    fprintf(out, "]}");
    scenarios_written++;
}

int main(int argc, char **argv)
{
    int first = argc > 1 ? atoi(argv[1]) : 10;
    int second = argc > 2 ? atoi(argv[2]) : 2;
    time_t made = time(NULL);
    char stamp[64];
    char title[64];
    char note[128];

    if (first < 1 || first > 100 || second < 1 || second > 100) {
        fprintf(stderr, "usage: ./visual [quantum] [second quantum], each 1 to 100 ms\n");
        return 1;
    }
    mkdir("visualizer", 0755);
    out = fopen("visualizer/trace.js", "w");
    if (out == NULL) {
        perror("visualizer/trace.js");
        return 1;
    }
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M UTC", gmtime(&made));
    fprintf(out, "const TRACE = {\"made\":\"%s\",\"cores\":%ld,\"scenarios\":[",
            stamp, sysconf(_SC_NPROCESSORS_ONLN));
    printf("█ running   z asleep   . waiting for a turn   blank: finished\n");

    scenario("coop", "Cooperative, no preemption",
             "There is no timer and no thread steps aside, so each one finishes before the next starts.",
             COOPERATIVE, 0, 0);
    snprintf(title, sizeof(title), "Preemptive, %d ms quantum", first);
    snprintf(note, sizeof(note), "A timer interrupts every %d ms, so the threads take turns.", first);
    scenario("rr-a", title, note, PREEMPTIVE, first, 0);
    snprintf(title, sizeof(title), "Preemptive, %d ms quantum", second);
    snprintf(note, sizeof(note), "The same work with %d ms turns. Compare the number of switches.", second);
    scenario("rr-b", title, note, PREEMPTIVE, second, 0);
    scenario("block-u", "Blocking call, uthreads",
             "T1 sleeps for 1 second. The kernel only sees one thread, so T2 and T3 stop too.",
             PREEMPTIVE, first, 1);
    scenario("block-p", "Blocking call, pthreads",
             "With pthreads only T1 sleeps. T2 and T3 carry on.",
             PTHREADS, 0, 1);
    scenario("cpu-p", "Busy work, pthreads",
             "The same work with pthreads. They use several cores at once, so it finishes much sooner.",
             PTHREADS, 0, 0);

    fprintf(out, "\n]};\n");
    fclose(out);
    printf("\nsaved visualizer/trace.js, open visualizer/index.html in a browser\n");
    return 0;
}
