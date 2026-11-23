#include "program.h"

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

static int resolve(void *handle, const char *name, void *target)
{
    dlerror();
    void *address = dlsym(handle, name);
    const char *error = dlerror();
    if (error != NULL) {
        fprintf(stderr, "%s\n", error);
        return -1;
    }
    memcpy(target, &address, sizeof address);
    return 0;
}

static int load_library(Library *library, int number)
{
    _Static_assert(sizeof library->derivative == sizeof(void *), "POSIX function pointer size");
    _Static_assert(sizeof library->sort == sizeof(void *), "POSIX function pointer size");

    const char *path = number == 1 ? "./libfirst.so" : "./libsecond.so";
    Library next = {0};
    next.handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (next.handle == NULL) {
        fprintf(stderr, "%s\n", dlerror());
        return -1;
    }
    if (resolve(next.handle, "Derivative", &next.derivative) == -1 ||
        resolve(next.handle, "Sort", &next.sort) == -1) {
        library_stop(&next);
        return -1;
    }

    next.number = number;
    if (library_stop(library) == -1) {
        library_stop(&next);
        return -1;
    }
    *library = next;
    return 0;
}

int library_start(Library *library)
{
    return load_library(library, 1);
}

void library_switch(Library *library)
{
    int next = library->number == 1 ? 2 : 1;
    if (load_library(library, next) == 0)
        printf("Library %d\n", next);
}

int library_stop(Library *library)
{
    if (library->handle != NULL && dlclose(library->handle) != 0) {
        fprintf(stderr, "%s\n", dlerror());
        return -1;
    }
    library->handle = NULL;
    return 0;
}
