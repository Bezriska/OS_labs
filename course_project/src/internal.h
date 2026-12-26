#ifndef INTERNAL_H
#define INTERNAL_H

#include "allocator.h"

union Block {
    struct { size_t size, requested; };
    max_align_t alignment;
};
typedef struct { Block *prev, *next; } Links;

#define ALIGNMENT _Alignof(max_align_t)
#define ROUND_UP(n) (((n) + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT)
#define MIN_BLOCK ROUND_UP(sizeof(Block) + sizeof(Links))

static inline Links *links(Block *b) { return (Links *)(b + 1); }

static inline void unlink_block(Block **head, Block *b) {
    Links l = *links(b);
    if (l.prev) links(l.prev)->next = l.next;
    else *head = l.next;
    if (l.next) links(l.next)->prev = l.prev;
}

static inline void insert_before(Block **head, Block *prev, Block *next, Block *b) {
    *links(b) = (Links){prev, next};
    if (prev) links(prev)->next = b;
    else *head = b;
    if (next) links(next)->prev = b;
}

static inline unsigned order_of(size_t size) {
    unsigned k = 0;
    while (size > 1) { size >>= 1; ++k; }
    return k;
}

Block *first_fit_take(Allocator *a, size_t need);
void first_fit_release(Allocator *a, Block *b);
Block *buddy_take(Allocator *a, size_t need);
void buddy_release(Allocator *a, Block *b);

#endif
