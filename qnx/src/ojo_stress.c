/*
 * ojo_stress - CPU hog for the demo: N threads that never yield, at a chosen priority.
 *
 * Below the AI (e.g. 30 < 40), QNX guarantees the AI still meets its deadline. Above it (e.g. 50),
 * the AI starves and misses frames, which is exactly why a real-time OS matters.
 *
 * usage: ojo_stress [-n threads] [-p priority] [-s seconds]
 */
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static volatile unsigned long long sink;

static void *burn(void *arg)
{
    for (;;) sink++;
    return arg;
}

int main(int argc, char **argv)
{
    int threads = 4, priority = 30, seconds = 30, opt;
    while ((opt = getopt(argc, argv, "n:p:s:")) != -1)
        switch (opt) {
        case 'n': threads = atoi(optarg); break;
        case 'p': priority = atoi(optarg); break;
        case 's': seconds = atoi(optarg); break;
        default: break;
        }

    /* the main thread sits one level above the hogs so it can always end the test */
    struct sched_param sp = { .sched_priority = priority < 254 ? priority + 1 : priority };
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);

    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
    sp.sched_priority = priority;
    pthread_attr_setschedparam(&attr, &sp);

    printf("ojo_stress: %d threads burning CPU at priority %d for %d s\n", threads, priority, seconds);
    for (int i = 0; i < threads; i++) {
        pthread_t t;
        if (pthread_create(&t, &attr, burn, NULL) != 0) perror("pthread_create");
    }
    sleep((unsigned)seconds);
    printf("ojo_stress: done\n");
    return EXIT_SUCCESS;
}
