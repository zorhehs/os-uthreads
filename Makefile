CC = gcc
CFLAGS = -Wall -Wextra -O2
PROGS = test_basic test_preempt test_edge test_blocking test_race bench visual

all: $(PROGS)

uthread.o: uthread.c uthread.h
	$(CC) $(CFLAGS) -c uthread.c

test_basic: test_basic.c uthread.o uthread.h
	$(CC) $(CFLAGS) -o test_basic test_basic.c uthread.o

test_preempt: test_preempt.c uthread.o uthread.h
	$(CC) $(CFLAGS) -o test_preempt test_preempt.c uthread.o

test_edge: test_edge.c uthread.o uthread.h
	$(CC) $(CFLAGS) -o test_edge test_edge.c uthread.o

test_race: test_race.c uthread.o uthread.h
	$(CC) $(CFLAGS) -o test_race test_race.c uthread.o

test_blocking: test_blocking.c uthread.o uthread.h
	$(CC) $(CFLAGS) -pthread -o test_blocking test_blocking.c uthread.o

visual: visual.c uthread.o uthread.h
	$(CC) $(CFLAGS) -pthread -o visual visual.c uthread.o

bench: bench.c uthread.o uthread.h
	$(CC) $(CFLAGS) -pthread -o bench bench.c uthread.o

clean:
	rm -f $(PROGS) *.o

.PHONY: all clean
