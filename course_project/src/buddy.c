#include "internal.h"

Block *buddy_take(Allocator *a, size_t need) {
    unsigned target = order_of(need - 1) + 1;
    unsigned k = target;
    unsigned limit = order_of(a->capacity);
    while (k <= limit && !a->heads[k]) ++k;
    if (k > limit) return NULL;

    Block *b = a->heads[k];
    unlink_block(&a->heads[k], b);
    while (k > target) {
        --k;
        b->size /= 2;
        Block *right = (Block *)((unsigned char *)b + b->size);
        *right = (Block){.size = b->size};
        insert_before(&a->heads[k], NULL, a->heads[k], right);
    }
    return b;
}

void buddy_release(Allocator *a, Block *b) {
    unsigned k = order_of(b->size);
    while (b->size < a->capacity) {
        size_t offset = (unsigned char *)b - a->base;
        size_t other = offset ^ b->size;
        Block *pair = (Block *)(a->base + other);
        if (pair->size != b->size || pair->requested) break;
        unlink_block(&a->heads[k], pair);
        if (other < offset) b = pair;
        b->size *= 2;
        ++k;
    }
    insert_before(&a->heads[k], NULL, a->heads[k], b);
}
