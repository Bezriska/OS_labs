#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <limits.h>
#include <stddef.h>

typedef enum { FIRST_FIT, BUDDY } Algorithm;
typedef union Block Block;

typedef struct {
    Algorithm algorithm;
    unsigned char *base;
    size_t capacity;
    Block *heads[sizeof(size_t) * CHAR_BIT];
} Allocator;

typedef struct {
    size_t requested, occupied, free_bytes, largest_free, free_blocks;
} Stats;

void *map_pool(size_t bytes);
int unmap_pool(void *base, size_t bytes);
int allocator_init(Allocator *a, Algorithm algorithm, void *base, size_t bytes);
void *allocator_alloc(Allocator *a, size_t bytes);
void allocator_free(Allocator *a, void *ptr);
Stats allocator_stats(const Allocator *a);

#endif
