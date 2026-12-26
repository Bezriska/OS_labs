#include "allocator.h"
#include <stdio.h>
#include <stdlib.h>

static void show(const Allocator *a, const char *event) {
    Stats s = allocator_stats(a);
    printf("%-16s %8zu %8zu %8zu %8zu %8zu\n", event, s.requested,
           s.occupied, s.free_bytes, s.largest_free, s.free_blocks);
}

static int demo(Algorithm alg, void *pool, size_t capacity) {
    Allocator a;
    if (allocator_init(&a, alg, pool, capacity)) return -1;
    puts(alg == FIRST_FIT ? "First Fit" : "Buddy System");
    puts("event             payload occupied     free  largest   blocks");
    show(&a, "start");
    void *x = allocator_alloc(&a, 128);
    void *y = allocator_alloc(&a, 128);
    if (!x || !y) return -1;
    show(&a, "A=128, B=128");
    allocator_free(&a, x);
    show(&a, "free A");
    void *z = allocator_alloc(&a, 64);
    if (!z) return -1;
    show(&a, "C=64");
    allocator_free(&a, y);
    allocator_free(&a, z);
    show(&a, "free B, C");
    return allocator_stats(&a).largest_free == capacity ? 0 : -1;
}

int main(void) {
    const size_t capacity = 1024;
    void *pool = map_pool(capacity);
    if (!pool) { perror("mmap"); return EXIT_FAILURE; }
    int failed = demo(FIRST_FIT, pool, capacity) || demo(BUDDY, pool, capacity);
    if (unmap_pool(pool, capacity)) { perror("munmap"); return EXIT_FAILURE; }
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
