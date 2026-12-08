#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(void)
{
    size_t count;
    if (scanf("%zu", &count) != 1 || count == 0 || count > SIZE_MAX / sizeof(int)) {
        fputs("Expected a positive array length\n", stderr);
        return 1;
    }

    int *array = malloc(count * sizeof *array);
    if (array == NULL) {
        perror("malloc");
        return 1;
    }
    for (size_t i = 0; i < count; ++i)
        array[i] = (int)(i % 100);

    uint64_t sum = 0;
    for (size_t i = 0; i < count; ++i)
        sum += (unsigned int)array[i];

    printf("PID=%ld n=%zu sum=%" PRIu64 "\n", (long)getpid(), count, sum);
    free(array);
    return 0;
}
