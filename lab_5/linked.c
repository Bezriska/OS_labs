#include "program.h"

#include <stdio.h>

int library_start(Library *library)
{
    library->derivative = Derivative;
    library->sort = Sort;
    library->number = 1;
    return 0;
}

void library_switch(Library *library)
{
    (void)library;
    puts("Error: switching is available in ./dynamic");
}

int library_stop(Library *library)
{
    (void)library;
    return 0;
}
