#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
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

int main(int argc, char **argv)
{
    char *end;
    if (argc != 2)
        return 1;
    errno = 0;
    long descriptor = strtol(argv[1], &end, 10);
    if (errno || end == argv[1] || *end || descriptor < 0 || descriptor > INT_MAX)
        return 1;

    if (setlocale(LC_CTYPE, "C.UTF-8") == NULL)
        setlocale(LC_CTYPE, "");

    int reply_fd = (int)descriptor;
    char *line = NULL;
    size_t capacity = 0;
    int result = 0;
    ssize_t length;
    while ((length = getline(&line, &capacity, stdin)) != -1) {
        char reply = 'N';
        if (starts_uppercase(line, (size_t)length)) {
            if (fwrite(line, 1, (size_t)length, stdout) != (size_t)length ||
                fflush(stdout) == EOF) {
                perror("write output");
                result = 1;
                break;
            }
            reply = 'Y';
        }

        ssize_t sent;
        do {
            sent = write(reply_fd, &reply, 1);
        } while (sent == -1 && errno == EINTR);
        if (sent != 1) {
            perror("write reply");
            result = 1;
            break;
        }
    }

    if (ferror(stdin)) {
        perror("getline");
        result = 1;
    }
    free(line);
    if (close(reply_fd) == -1) {
        perror("close reply");
        result = 1;
    }
    return result;
}
