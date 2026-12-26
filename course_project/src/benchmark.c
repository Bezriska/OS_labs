#include "internal.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { POOL = 1 << 20, N = 1024, RUNS = 15, BATCHES = 8 };
enum Scenario { FIXED, RANDOM, SHUFFLE, HOLES, PRESSURE, BOUNDARY, CASES };
static const char *names[] = {"fixed", "random", "shuffle", "holes", "pressure", "boundary"};

typedef struct {
    size_t sizes[N], order[N], refill[N / 2];
} Trace;

static uint32_t next_random(uint32_t *state) {
    *state = (uint32_t)((uint64_t)*state * 1664525u + 1013904223u);
    return *state >> 8;
}

static void prepare(Trace *t, enum Scenario scenario, uint32_t seed) {
    for (size_t i = 0; i < N; ++i) {
        size_t r = next_random(&seed);
        if (scenario == FIXED) t->sizes[i] = 128;
        else if (scenario == PRESSURE) t->sizes[i] = 1 + r % 3072;
        else if (scenario == BOUNDARY) t->sizes[i] = 255 - sizeof(Block) + i % 3;
        else t->sizes[i] = 1 + r % 768;
        t->order[i] = i;
        if (i < N / 2) t->refill[i] = 1 + next_random(&seed) % 512;
    }
    if (scenario == SHUFFLE || scenario == HOLES) {
        for (size_t i = N - 1; i > 0; --i) {
            size_t j = next_random(&seed) % (i + 1);
            size_t tmp = t->order[i];
            t->order[i] = t->order[j];
            t->order[j] = tmp;
        }
    }
}

static uint64_t now(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }
    return (uint64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

static int measure(Allocator *a, const Trace *t, enum Scenario scenario, int run) {
    void *p[N], *live[N];
    uint64_t allocation = 0, release = 0;
    size_t count = 0, attempts = scenario == HOLES ? N / 2 : N;
    Stats s = {0};
    for (int batch = 0; batch < BATCHES; ++batch) {
        if (scenario == HOLES) {
            for (size_t i = 0; i < N; ++i) p[i] = allocator_alloc(a, t->sizes[i]);
            for (size_t i = 0; i < N; i += 2) allocator_free(a, p[i]);
        }
        uint64_t start = now();
        if (scenario == HOLES) {
            for (size_t i = 0; i < N / 2; ++i) p[2*i] = allocator_alloc(a, t->refill[i]);
        } else {
            for (size_t i = 0; i < N; ++i) p[i] = allocator_alloc(a, t->sizes[i]);
        }
        allocation += now() - start;
        s = allocator_stats(a);
        count = 0;
        for (size_t i = 0; i < N; ++i) {
            void *ptr = p[t->order[i]];
            if (ptr) live[count++] = ptr;
        }
        if (!count || (scenario == HOLES && count < N / 2)) return -1;
        start = now();
        for (size_t i = 0; i < count; ++i) allocator_free(a, live[i]);
        release += now() - start;
        if (allocator_stats(a).largest_free != POOL) return -1;
    }
    if (run) {
        printf("%s,%s,%d,%.3f,%.3f,%zu,%zu,%zu,%zu,%zu,%zu,%zu\n",
               names[scenario], a->algorithm == BUDDY ? "Buddy" : "First Fit", run,
               (double)allocation / (BATCHES * attempts),
               (double)release / (BATCHES * count), attempts, N - count,
               s.requested, s.occupied, s.free_bytes, s.largest_free, s.free_blocks);
    }
    return 0;
}

int main(void) {
    void *pool = map_pool(POOL);
    if (!pool) { perror("mmap"); return EXIT_FAILURE; }
    memset(pool, 0, POOL);
    puts("scenario,algorithm,run,alloc_ns,free_ns,attempts,failed,requested,occupied,free_bytes,largest_free,free_blocks");
    int status = EXIT_SUCCESS;
    for (int scenario = 0; scenario < CASES; ++scenario) {
        for (int run = 0; run <= RUNS; ++run) {
            Trace t;
            prepare(&t, scenario, 1500 + run);
            for (int i = 0; i < 2; ++i) {
                Allocator a;
                Algorithm alg = (run + i) % 2 ? BUDDY : FIRST_FIT;
                if (allocator_init(&a, alg, pool, POOL) || measure(&a, &t, scenario, run)) {
                    fprintf(stderr, "Invalid state: %s, run %d\n", names[scenario], run);
                    status = EXIT_FAILURE;
                    goto done;
                }
            }
        }
    }
done:
    if (unmap_pool(pool, POOL)) { perror("munmap"); return EXIT_FAILURE; }
    return status;
}
