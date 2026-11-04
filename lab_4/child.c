#include "shared.h"

#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>
#include <wctype.h>

static int starts_uppercase(const char *line, size_t length)
{
    wchar_t first;
    mbstate_t state = {0};
    size_t decoded = mbrtowc(&first, line, length, &state);
    return decoded > 0 && decoded != (size_t)-1 && decoded != (size_t)-2 &&
           iswupper(first);
}

static int wait_for_line(Shared *shared, pid_t parent)
{
    for (;;) {
        struct timespec deadline;
        if (clock_gettime(CLOCK_REALTIME, &deadline) == -1)
            return -1;
        ++deadline.tv_sec;
        if (sem_timedwait(&shared->ready, &deadline) == 0)
            return 0;
        if (errno != ETIMEDOUT && errno != EINTR)
            return -1;
        if (getppid() != parent || parent == 1) {
            errno = EPIPE;
            return -1;
        }
    }
}

static int process_lines(int fd, Shared *shared)
{
    pid_t parent = getppid();
    for (;;) {
        if (wait_for_line(shared, parent) == -1) {
            perror("sem_timedwait ready");
            return 1;
        }
        if (shared->stop)
            return 0;

        size_t length = shared->length;
        size_t bytes = sizeof *shared + length;
        const char *mapping = mmap(NULL, bytes, PROT_READ, MAP_SHARED, fd, 0);
        if (mapping == MAP_FAILED) {
            perror("mmap line");
            return 1;
        }

        const char *line = mapping + sizeof *shared;
        int accepted = starts_uppercase(line, length);
        int failed = accepted &&
            (fwrite(line, 1, length, stdout) != length || fflush(stdout) == EOF);
        if (failed)
            perror("write output");
        if (munmap((void *)mapping, bytes) == -1) {
            perror("munmap line");
            return 1;
        }
        if (failed)
            return 1;

        shared->accepted = accepted;
        if (sem_post(&shared->done) == -1) {
            perror("sem_post done");
            return 1;
        }
    }
}

int main(int argc, char **argv)
{
    char *end;
    if (argc != 2)
        return 1;
    errno = 0;
    long descriptor = strtol(argv[1], &end, 10);
    if (errno || end == argv[1] || *end || descriptor < 0 || descriptor > INT_MAX)
        return 1;
    int fd = (int)descriptor;
    if (setlocale(LC_CTYPE, "C.UTF-8") == NULL)
        setlocale(LC_CTYPE, "");

    Shared *shared = mmap(NULL, sizeof *shared, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (shared == MAP_FAILED) {
        perror("mmap shared header");
        close(fd);
        return 1;
    }
    int result = process_lines(fd, shared);
    if (munmap(shared, sizeof *shared) == -1) {
        perror("munmap header");
        result = 1;
    }
    if (close(fd) == -1) {
        perror("close shared file");
        result = 1;
    }
    return result;
}
