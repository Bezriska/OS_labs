#ifndef SHARED_H
#define SHARED_H

#include <semaphore.h>
#include <stddef.h>

typedef struct {
    sem_t ready;
    sem_t done;
    size_t length;
    int stop;
    int accepted;
} Shared;

/* A line begins at offset sizeof(Shared) in the same file. */

#endif
