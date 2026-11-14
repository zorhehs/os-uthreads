#ifndef UTHREAD_H
#define UTHREAD_H

#define MAX_THREADS 64
#define STACK_SIZE (64 * 1024)
#define DEFAULT_QUANTUM_MS 10

void uthread_init(int preempt_on, int quantum_ms);
int uthread_create(void (*fn)(void *), void *arg);
void uthread_yield(void);
void uthread_exit(void);
int uthread_join(int tid);
int uthread_self(void);
long uthread_switches(void);
void uthread_mutex_lock(int *mutex);
void uthread_mutex_unlock(int *mutex);

#endif
