#include "internal.h"

Block *first_fit_take(Allocator *a, size_t need) {
    Block **head = &a->heads[0];
    Block *b = *head;
    while (b && b->size < need) b = links(b)->next;
    if (!b) return NULL;

    Links neighbors = *links(b);
    unlink_block(head, b);
    if (b->size - need >= MIN_BLOCK) {
        Block *rest = (Block *)((unsigned char *)b + need);
        *rest = (Block){.size = b->size - need};
        b->size = need;
        insert_before(head, neighbors.prev, neighbors.next, rest);
    }
    return b;
}

void first_fit_release(Allocator *a, Block *b) {
    Block **head = &a->heads[0], *prev = NULL, *next = *head;
    while (next && (unsigned char *)next < (unsigned char *)b) {
        prev = next;
        next = links(next)->next;
    }
    if (prev && (unsigned char *)prev + prev->size == (unsigned char *)b) {
        prev->size += b->size;
        b = prev;
    } else {
        insert_before(head, prev, next, b);
    }
    if (next && (unsigned char *)b + b->size == (unsigned char *)next) {
        unlink_block(head, next);
        b->size += next->size;
    }
}
