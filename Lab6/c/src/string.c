#include "string.h"

/***** Private constants *****/

/***** Private types *****/

/***** Private data *****/

/***** Private function declarations *****/

/***** Function implementations *****/

int strcmp(const char *lhs, const char *rhs)
{
    while (*lhs != '\0' && *lhs == *rhs) {
        lhs++;
        rhs++;
    }

    return (unsigned char) *lhs - (unsigned char) *rhs;
}

int strncmp(const char *lhs, const char *rhs, size_t count)
{
    while (count > 0 && *lhs != '\0' && *lhs == *rhs) {
        lhs++;
        rhs++;
        count--;
    }

    if (count == 0) {
        return 0;
    }

    return (unsigned char) *lhs - (unsigned char) *rhs;
}

size_t strlen(const char *str)
{
    size_t length = 0;

    while (str[length] != '\0') {
        length++;
    }

    return length;
}
