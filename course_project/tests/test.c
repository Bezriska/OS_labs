#include "../src/internal.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { POOL = 65536, COUNT = 128 };

static void empty(Allocator *a) {
    Stats s = allocator_stats(a);
    assert(!s.requested && !s.occupied && s.free_bytes == POOL);
    assert(s.free_blocks == 1 && s.largest_free == POOL);
    void *p = allocator_alloc(a, POOL - 64);
    assert(p);
    allocator_free(a, p);
}

static void limits(Allocator *a) {
    assert(!allocator_alloc(a, 0) && !allocator_alloc(a, SIZE_MAX));
    assert(!allocator_alloc(a, POOL));
    allocator_free(a, NULL);
    static void *p[POOL / MIN_BLOCK + 1];
    size_t n = 0;
    while ((p[n] = allocator_alloc(a, 1))) {
        assert((uintptr_t)p[n] % _Alignof(max_align_t) == 0);
        ++n;
        assert(n <= POOL / MIN_BLOCK);
    }
    assert(n && allocator_stats(a).requested == n);
    for (size_t i = 0; i < n; i += 2) allocator_free(a, p[i]);
    assert(!allocator_alloc(a, POOL / 2));
    for (size_t i = 1; i < n; i += 2) allocator_free(a, p[i]);
    empty(a);
}

static void policy(Allocator *a) {
    void *p[4];
    for (int i = 0; i < 4; ++i) {
        p[i] = allocator_alloc(a, 150);
        assert(p[i]);
    }
    if (a->algorithm == BUDDY) assert(allocator_stats(a).occupied == 4 * 256);
    allocator_free(a, p[2]);
    allocator_free(a, p[0]);
    void *q = allocator_alloc(a, 100);
    assert(q);
    if (a->algorithm == FIRST_FIT) assert(q == p[0]);
    allocator_free(a, q);
    allocator_free(a, p[1]);
    allocator_free(a, p[3]);
    empty(a);
}

static void check_lists(const Allocator *a, Stats s) {
    size_t count = 0, bytes = 0;
    for (unsigned k = 0; k < sizeof(a->heads) / sizeof(a->heads[0]); ++k) {
        Block *prev = NULL;
        for (Block *b = a->heads[k]; b; b = links(b)->next) {
            ++count;
            assert(count <= s.free_blocks);
            size_t offset = (unsigned char *)b - a->base;
            assert(offset < a->capacity && offset % ALIGNMENT == 0);
            assert(b->size >= MIN_BLOCK && b->size <= a->capacity - offset);
            assert(!b->requested && links(b)->prev == prev);
            if (a->algorithm == BUDDY) {
                assert(b->size == ((size_t)1 << k) && offset % b->size == 0);
                if (b->size < a->capacity) {
                    Block *pair = (Block *)(a->base + (offset ^ b->size));
                    assert(pair->size != b->size || pair->requested);
                }
            } else {
                assert(k == 0);
                if (prev) assert((unsigned char *)prev + prev->size < (unsigned char *)b);
            }
            bytes += b->size;
            prev = b;
        }
    }
    assert(count == s.free_blocks && bytes == s.free_bytes);
}

static void stress(Allocator *a) {
    unsigned char *p[COUNT] = {0};
    size_t sizes[COUNT] = {0}, total = 0;
    uint32_t seed = 15;
    for (int step = 0; step < 50000; ++step) {
        seed = (uint32_t)((uint64_t)seed * 1664525u + 1013904223u);
        unsigned i = (seed >> 16) % COUNT;
        if (p[i]) {
            for (size_t j = 0; j < sizes[i]; ++j) assert(p[i][j] == i + 1);
            allocator_free(a, p[i]);
            p[i] = NULL;
            total -= sizes[i];
        } else {
            sizes[i] = 1 + seed % 2048;
            p[i] = allocator_alloc(a, sizes[i]);
            if (p[i]) {
                assert((uintptr_t)p[i] % _Alignof(max_align_t) == 0);
                assert(p[i] >= a->base && p[i] <= a->base + POOL - sizes[i]);
                memset(p[i], i + 1, sizes[i]);
                total += sizes[i];
            }
        }
        Stats s = allocator_stats(a);
        assert(s.requested == total && s.occupied >= total);
        assert(s.occupied + s.free_bytes == POOL);
        check_lists(a, s);
    }
    for (unsigned i = 0; i < COUNT; ++i) {
        if (p[i]) {
            for (size_t j = 0; j < sizes[i]; ++j) assert(p[i][j] == i + 1);
            allocator_free(a, p[i]);
        }
    }
    empty(a);
}

int main(void) {
    void *pool = map_pool(POOL);
    assert(pool);
    Allocator a;
    assert(allocator_init(&a, FIRST_FIT, pool, POOL - 1) != 0);
    assert(allocator_init(&a, BUDDY, (char *)pool + 1, POOL / 2) != 0);
    for (int alg = FIRST_FIT; alg <= BUDDY; ++alg) {
        assert(allocator_init(&a, alg, pool, POOL) == 0);
        limits(&a);
        policy(&a);
        stress(&a);
        puts(alg == FIRST_FIT ? "First Fit: OK" : "Buddy: OK");
    }
    int result = unmap_pool(pool, POOL);
    assert(result == 0);
    return result;
}
