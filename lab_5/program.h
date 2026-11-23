#ifndef PROGRAM_H
#define PROGRAM_H

#include "contract.h"

typedef struct {
    float (*derivative)(float, float);
    int *(*sort)(int *);
    void *handle;
    int number;
} Library;

int library_start(Library *library);
void library_switch(Library *library);
int library_stop(Library *library);

#endif
