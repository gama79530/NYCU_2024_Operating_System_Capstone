#ifndef LAB6_C_STRING_H
#define LAB6_C_STRING_H

#include "types.h"

/** Compare two null-terminated strings using unsigned character values. */
int strcmp(const char *lhs, const char *rhs);

/** Compare at most count characters using unsigned character values. */
int strncmp(const char *lhs, const char *rhs, size_t count);

/** Return the length of a null-terminated string. */
size_t strlen(const char *str);

/** Parse exactly count digits in base 2 through 36. */
bool strntoul(const char *str, size_t count, unsigned int base, unsigned long *value);

#endif
