#include "program.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static int parse_int(char **cursor, int *value)
{
    char *end;
    errno = 0;
    long parsed = strtol(*cursor, &end, 10);
    if (errno || end == *cursor || parsed < INT_MIN || parsed > INT_MAX ||
        (*end && !isspace((unsigned char)*end)))
        return -1;
    *cursor = end;
    *value = (int)parsed;
    return 0;
}

static int parse_float(char **cursor, float *value)
{
    char *end;
    errno = 0;
    float parsed = strtof(*cursor, &end);
    if (errno || end == *cursor || !isfinite(parsed) ||
        (*end && !isspace((unsigned char)*end)))
        return -1;
    *cursor = end;
    *value = parsed;
    return 0;
}

static int at_end(const char *text)
{
    while (isspace((unsigned char)*text))
        ++text;
    return *text == '\0';
}

static void derivative(Library *library, char *args)
{
    float point, step;
    if (parse_float(&args, &point) == -1 || parse_float(&args, &step) == -1 ||
        step == 0.0f || !at_end(args)) {
        puts("Error: expected 1 A deltaX with nonzero deltaX");
        return;
    }
    printf("%.8g\n", library->derivative(point, step));
}

static void sort(Library *library, char *args)
{
    int count;
    if (parse_int(&args, &count) == -1 || count < 0 ||
        (size_t)count > SIZE_MAX / sizeof(int) - 1) {
        puts("Error: expected 2 n followed by n integers");
        return;
    }

    int *array = malloc(((size_t)count + 1) * sizeof *array);
    if (array == NULL) {
        perror("malloc");
        return;
    }
    array[0] = count;
    size_t n = (size_t)count;
    for (size_t i = 1; i <= n; ++i) {
        if (parse_int(&args, &array[i]) == -1) {
            puts("Error: expected exactly n integers");
            free(array);
            return;
        }
    }
    if (!at_end(args)) {
        puts("Error: expected exactly n integers");
        free(array);
        return;
    }

    int *sorted = library->sort(array);
    for (size_t i = 1; i <= n; ++i)
        printf("%s%d", i == 1 ? "" : " ", sorted[i]);
    putchar('\n');
    free(array);
}

int main(void)
{
    Library library = {0};
    if (library_start(&library) == -1)
        return 1;

    char *line = NULL;
    size_t capacity = 0;
    while (getline(&line, &capacity, stdin) != -1) {
        char *args = line;
        int command;
        if (at_end(args))
            continue;
        if (parse_int(&args, &command) == -1) {
            puts("Error: use 0, 1 A deltaX or 2 n values");
        } else if (command == 0 && at_end(args)) {
            library_switch(&library);
        } else if (command == 1) {
            derivative(&library, args);
        } else if (command == 2) {
            sort(&library, args);
        } else {
            puts("Error: use 0, 1 A deltaX or 2 n values");
        }
    }

    int result = 0;
    if (ferror(stdin)) {
        perror("getline");
        result = 1;
    }
    free(line);
    if (library_stop(&library) == -1)
        result = 1;
    return result;
}
