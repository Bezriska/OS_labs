#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int send_line(int fd, const char *line, size_t length)
{
    while (length > 0) {
        ssize_t written = write(fd, line, length);
        if (written == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        line += written;
        length -= (size_t)written;
    }
    return 0;
}

static int finish_child(pid_t child)
{
    int status;
    pid_t result;
    do {
        result = waitpid(child, &status, 0);
    } while (result == -1 && errno == EINTR);

    if (result == -1) {
        perror("waitpid");
        return 1;
    }
    return !WIFEXITED(status) || WEXITSTATUS(status) != 0;
}

static int run_parent(int *input, int replies, char **line, size_t *capacity)
{
    size_t number = 0;
    ssize_t length;
    while ((length = getline(line, capacity, stdin)) != -1) {
        if (send_line(*input, *line, (size_t)length) == -1) {
            perror("write");
            return 1;
        }

        /* EOF frames a final line that has no newline. */
        if ((*line)[length - 1] != '\n') {
            int closed = close(*input);
            *input = -1;
            if (closed == -1) {
                perror("close data pipe");
                return 1;
            }
        }

        char reply;
        ssize_t received;
        do {
            received = read(replies, &reply, 1);
        } while (received == -1 && errno == EINTR);
        if (received == -1) {
            perror("read");
            return 1;
        }
        if (received == 0) {
            fputs("Child closed the reply pipe\n", stderr);
            return 1;
        }

        ++number;
        if (reply == 'N')
            printf("Error: line %zu must start with an uppercase letter\n", number);
    }
    if (ferror(stdin)) {
        perror("getline");
        return 1;
    }
    return 0;
}

int main(void)
{
    char *line = NULL;
    size_t capacity = 0;
    int data[2], replies[2];
    int output = -1;
    int result = 1;

    if (getline(&line, &capacity, stdin) == -1) {
        fputs("Expected the output filename on the first line\n", stderr);
        goto done;
    }
    line[strcspn(line, "\r\n")] = '\0';
    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("signal");
        goto done;
    }
    output = open(line, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (output == -1) {
        perror("open output");
        goto done;
    }
    if (pipe(data) == -1) {
        perror("pipe data");
        goto done;
    }
    if (pipe(replies) == -1) {
        perror("pipe replies");
        close(data[0]);
        close(data[1]);
        goto done;
    }

    char reply_fd[32];
    snprintf(reply_fd, sizeof reply_fd, "%d", replies[1]);
    pid_t child = fork();
    if (child == 0) {
        close(data[1]);
        close(replies[0]);
        if (dup2(data[0], STDIN_FILENO) == -1 ||
            dup2(output, STDOUT_FILENO) == -1) {
            perror("dup2");
            _exit(1);
        }
        close(data[0]);
        close(output);
        execl("./child", "child", reply_fd, (char *)NULL);
        perror("execl");
        _exit(1);
    }

    close(data[0]);
    close(replies[1]);
    if (child == -1) {
        perror("fork");
    } else {
        fprintf(stderr, "parent PID=%ld child PID=%ld\n", (long)getpid(), (long)child);
        result = run_parent(&data[1], replies[0], &line, &capacity);
    }
    if (data[1] != -1 && close(data[1]) == -1) {
        perror("close data pipe");
        result = 1;
    }
    close(replies[0]);
    if (child > 0 && finish_child(child) != 0)
        result = 1;

done:
    if (output != -1 && close(output) == -1) {
        perror("close output");
        result = 1;
    }
    free(line);
    return result;
}
