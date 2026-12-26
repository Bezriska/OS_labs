#include "internal.h"
#include <stdint.h>
#include <sys/mman.h>

void *map_pool(size_t bytes) {
    void *p = mmap(NULL, bytes, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? NULL : p;
}

int unmap_pool(void *base, size_t bytes) {
    return munmap(base, bytes);
}

int allocator_init(Allocator *a, Algorithm algorithm, void *base, size_t bytes) {
    if (!a || !base || (uintptr_t)base % ALIGNMENT || bytes < MIN_BLOCK ||
        bytes > PTRDIFF_MAX || (bytes & (bytes - 1)) ||
        (algorithm != FIRST_FIT && algorithm != BUDDY)) return -1;

    *a = (Allocator){.algorithm = algorithm, .base = base, .capacity = bytes};
    Block *first = base;
    *first = (Block){.size = bytes};
    unsigned index = algorithm == BUDDY ? order_of(bytes) : 0;
    insert_before(&a->heads[index], NULL, NULL, first);
    return 0;
}

void *allocator_alloc(Allocator *a, size_t bytes) {
    if (!bytes || bytes > a->capacity - sizeof(Block)) return NULL;
    size_t need = ROUND_UP(bytes + sizeof(Block));
    if (need < MIN_BLOCK) need = MIN_BLOCK;
    Block *b = a->algorithm == FIRST_FIT ? first_fit_take(a, need)
                                         : buddy_take(a, need);
    if (!b) return NULL;
    b->requested = bytes;
    return b + 1;
}

void allocator_free(Allocator *a, void *ptr) {
    if (!ptr) return;
    Block *b = (Block *)ptr - 1;
    b->requested = 0;
    if (a->algorithm == FIRST_FIT) first_fit_release(a, b);
    else buddy_release(a, b);
}

Stats allocator_stats(const Allocator *a) {
    Stats s = {0};
    for (size_t offset = 0; offset < a->capacity; ) {
        const Block *b = (const Block *)(a->base + offset);
        if (b->requested) {
            s.requested += b->requested;
            s.occupied += b->size;
        } else {
            s.free_blocks++;
            s.free_bytes += b->size;
            if (s.largest_free < b->size) s.largest_free = b->size;
        }
        offset += b->size;
    }
    return s;
}
