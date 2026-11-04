#include "shared.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int receive_reply(Shared *shared, pid_t *child)
{
    for (;;) {
        struct timespec deadline;
        if (clock_gettime(CLOCK_REALTIME, &deadline) == -1)
            return -1;
        ++deadline.tv_sec;
        if (sem_timedwait(&shared->done, &deadline) == 0)
            return 0;
        if (errno == EINTR)
            continue;
        if (errno != ETIMEDOUT)
            return -1;

        pid_t finished = waitpid(*child, NULL, WNOHANG);
        if (finished > 0) {
            *child = -1;
            errno = EPIPE;
            return -1;
        }
        if (finished == -1 && errno != EINTR)
            return -1;
    }
}

static int send_line(int fd, Shared *shared, const char *line, size_t length)
{
    size_t bytes = sizeof *shared + length;
    off_t size = (off_t)bytes;
    if (size < 0 || (size_t)size != bytes) {
        errno = EOVERFLOW;
        return -1;
    }
    if (ftruncate(fd, size) == -1)
        return -1;

    char *mapping = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (mapping == MAP_FAILED)
        return -1;
    memcpy(mapping + sizeof *shared, line, length);
    if (munmap(mapping, bytes) == -1)
        return -1;

    shared->length = length;
    return sem_post(&shared->ready);
}

static int run_parent(int fd, Shared *shared, pid_t *child, char **line, size_t *capacity)
{
    size_t number = 0;
    ssize_t length;
    while ((length = getline(line, capacity, stdin)) != -1) {
        if (send_line(fd, shared, *line, (size_t)length) == -1) {
            perror("publish line");
            return 1;
        }
        if (receive_reply(shared, child) == -1) {
            perror("wait for child reply");
            return 1;
        }
        ++number;
        if (!shared->accepted)
            printf("Error: line %zu must start with an uppercase letter\n", number);
    }
    if (ferror(stdin)) {
        perror("getline");
        return 1;
    }
    return 0;
}

static int stop_child(Shared *shared, pid_t child)
{
    if (child < 0)
        return 1;

    shared->stop = 1;
    if (sem_post(&shared->ready) == -1) {
        perror("sem_post stop");
        if (kill(child, SIGTERM) == -1 && errno != ESRCH)
            perror("kill");
    }
    int status;
    pid_t finished;
    do {
        finished = waitpid(child, &status, 0);
    } while (finished == -1 && errno == EINTR);
    if (finished == -1) {
        perror("waitpid");
        return 1;
    }
    return !WIFEXITED(status) || WEXITSTATUS(status) != 0;
}

int main(void)
{
    char *line = NULL;
    size_t capacity = 0;
    int output = -1, fd = -1;
    Shared *shared = MAP_FAILED;
    int ready_initialized = 0, done_initialized = 0;
    int result = 1;

    if (getline(&line, &capacity, stdin) == -1) {
        fputs("Expected the output filename on the first line\n", stderr);
        goto cleanup;
    }
    line[strcspn(line, "\r\n")] = '\0';
    output = open(line, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (output == -1) {
        perror("open output");
        goto cleanup;
    }

    char temporary[] = "/tmp/oslab4-XXXXXX";
    fd = mkstemp(temporary);
    if (fd == -1) {
        perror("mkstemp");
        goto cleanup;
    }
    if (unlink(temporary) == -1 || ftruncate(fd, sizeof *shared) == -1) {
        perror("prepare shared file");
        goto cleanup;
    }
    shared = mmap(NULL, sizeof *shared, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (shared == MAP_FAILED) {
        perror("mmap shared header");
        goto cleanup;
    }
    if (sem_init(&shared->ready, 1, 0) == -1) {
        perror("sem_init ready");
        goto cleanup;
    }
    ready_initialized = 1;
    if (sem_init(&shared->done, 1, 0) == -1) {
        perror("sem_init done");
        goto cleanup;
    }
    done_initialized = 1;

    char mapping_fd[32];
    snprintf(mapping_fd, sizeof mapping_fd, "%d", fd);
    pid_t child = fork();
    if (child == -1) {
        perror("fork");
        goto cleanup;
    }
    if (child == 0) {
        if (dup2(output, STDOUT_FILENO) == -1) {
            perror("dup2");
            _exit(1);
        }
        close(output);
        execl("./child", "child", mapping_fd, (char *)NULL);
        perror("execl");
        _exit(1);
    }

    fprintf(stderr, "parent PID=%ld child PID=%ld\n", (long)getpid(), (long)child);
    result = run_parent(fd, shared, &child, &line, &capacity);
    if (stop_child(shared, child) != 0)
        result = 1;

cleanup:
    if (done_initialized && sem_destroy(&shared->done) == -1) {
        perror("sem_destroy done");
        result = 1;
    }
    if (ready_initialized && sem_destroy(&shared->ready) == -1) {
        perror("sem_destroy ready");
        result = 1;
    }
    if (shared != MAP_FAILED && munmap(shared, sizeof *shared) == -1) {
        perror("munmap header");
        result = 1;
    }
    if (fd != -1 && close(fd) == -1) {
        perror("close shared file");
        result = 1;
    }
    if (output != -1 && close(output) == -1) {
        perror("close output");
        result = 1;
    }
    free(line);
    return result;
}
