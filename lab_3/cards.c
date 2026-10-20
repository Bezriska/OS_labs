#include <ctype.h>
#include <errno.h>
#include <getopt.h>
#include <inttypes.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    uint64_t rounds;
    uint64_t matches;
    unsigned int random_state;
    long tid;
} Work;

static unsigned int draw(unsigned int count, unsigned int *state)
{
    unsigned long range = (unsigned long)RAND_MAX + 1;
    unsigned long limit = range - range % count;
    unsigned int value;
    do {
        value = (unsigned int)rand_r(state);
    } while (value >= limit);
    return value % count;
}

static void *experiment(void *argument)
{
    Work *work = argument;
    work->tid = (long)gettid();

    for (uint64_t i = 0; i < work->rounds; ++i) {
        unsigned int first = draw(52, &work->random_state);
        unsigned int second = draw(51, &work->random_state);
        if (second >= first)
            ++second;

        if (first % 13 == second % 13)
            ++work->matches;
    }
    return NULL;
}

static int parse_positive(const char *text, uint64_t *value)
{
    char *end;
    if (!isdigit((unsigned char)text[0]))
        return -1;
    errno = 0;
    uintmax_t parsed = strtoumax(text, &end, 10);
    if (errno || *end || parsed == 0 || parsed > UINT64_MAX)
        return -1;
    *value = parsed;
    return 0;
}

int main(int argc, char **argv)
{
    uint64_t rounds = 0, limit = 0, seed = 42;
    int option;
    while ((option = getopt(argc, argv, "n:t:s:")) != -1) {
        switch (option) {
        case 'n':
            if (parse_positive(optarg, &rounds) == 0)
                continue;
            break;
        case 't':
            if (parse_positive(optarg, &limit) == 0)
                continue;
            break;
        case 's':
            if (parse_positive(optarg, &seed) == 0 && seed <= UINT_MAX)
                continue;
            break;
        }
        fputs("Expected a positive value for the option\n", stderr);
        return 1;
    }
    if (!rounds || !limit || optind != argc) {
        fprintf(stderr, "Usage: %s -n rounds -t max_threads [-s seed]\n", argv[0]);
        return 1;
    }

    uint64_t count = limit < rounds ? limit : rounds;
    if (count > SIZE_MAX / sizeof(Work) || count > SIZE_MAX / sizeof(pthread_t)) {
        fputs("Thread count is too large\n", stderr);
        return 1;
    }

    size_t n = (size_t)count;
    Work *work = calloc(n, sizeof *work);
    pthread_t *threads = calloc(n, sizeof *threads);
    if (work == NULL || threads == NULL) {
        perror("calloc");
        free(work);
        free(threads);
        return 1;
    }

    printf("PID=%ld workers=%zu rounds=%" PRIu64 "\n", (long)getpid(), n, rounds);
    fflush(stdout);
    struct timespec start, finish;
    if (clock_gettime(CLOCK_MONOTONIC, &start) == -1) {
        perror("clock_gettime");
        free(work);
        free(threads);
        return 1;
    }

    size_t started = 0;
    int result = 0;
    for (; started < n; ++started) {
        work[started].rounds = rounds / n + (started < rounds % n);
        work[started].random_state = (unsigned int)seed + (unsigned int)started * 9871U;
        int error = pthread_create(&threads[started], NULL, experiment, &work[started]);
        if (error != 0) {
            fprintf(stderr, "pthread_create: %s\n", strerror(error));
            result = 1;
            break;
        }
    }

    for (size_t i = 0; i < started; ++i) {
        int error = pthread_join(threads[i], NULL);
        if (error != 0) {
            fprintf(stderr, "pthread_join: %s\n", strerror(error));
            return 1;
        }
    }
    if (clock_gettime(CLOCK_MONOTONIC, &finish) == -1) {
        perror("clock_gettime");
        result = 1;
    }

    if (result == 0) {
        uint64_t total = 0;
        for (size_t i = 0; i < n; ++i) {
            printf("TID=%ld rounds=%" PRIu64 " matches=%" PRIu64 "\n",
                   work[i].tid, work[i].rounds, work[i].matches);
            total += work[i].matches;
        }
        double elapsed = (double)(finish.tv_sec - start.tv_sec) +
                         (double)(finish.tv_nsec - start.tv_nsec) / 1e9;
        printf("matches=%" PRIu64 " probability=%.8f expected=%.8f time_s=%.6f\n",
               total, (double)total / (double)rounds, 1.0 / 17.0, elapsed);
    }

    free(work);
    free(threads);
    return result;
}
