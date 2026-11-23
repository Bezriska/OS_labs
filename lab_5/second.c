#include "contract.h"

#include <math.h>
#include <stddef.h>

float Derivative(float A, float deltaX)
{
    return (float)((cos((double)A + deltaX) - cos((double)A - deltaX)) / (2.0 * deltaX));
}

static ptrdiff_t partition(int *array, ptrdiff_t left, ptrdiff_t right)
{
    int pivot = array[left + (right - left) / 2];
    ptrdiff_t i = left - 1;
    ptrdiff_t j = right + 1;

    for (;;) {
        do {
            ++i;
        } while (array[i] < pivot);
        do {
            --j;
        } while (array[j] > pivot);
        if (i >= j)
            return j;

        int temporary = array[i];
        array[i] = array[j];
        array[j] = temporary;
    }
}

static void quicksort(int *array, ptrdiff_t left, ptrdiff_t right)
{
    while (left < right) {
        ptrdiff_t middle = partition(array, left, right);
        if (middle - left < right - middle) {
            quicksort(array, left, middle);
            left = middle + 1;
        } else {
            quicksort(array, middle + 1, right);
            right = middle;
        }
    }
}

int *Sort(int *array)
{
    quicksort(array, 1, array[0]);
    return array;
}
