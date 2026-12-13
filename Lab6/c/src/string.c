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
