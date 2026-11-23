#include "contract.h"

#include <math.h>

float Derivative(float A, float deltaX)
{
    return (float)((cos((double)A + deltaX) - cos(A)) / deltaX);
}

int *Sort(int *array)
{
    int count = array[0];
    for (int end = count; end > 1; --end) {
        int changed = 0;
        for (int i = 1; i < end; ++i) {
            if (array[i] > array[i + 1]) {
                int temporary = array[i];
                array[i] = array[i + 1];
                array[i + 1] = temporary;
                changed = 1;
            }
        }
        if (!changed)
            break;
    }
    return array;
}
