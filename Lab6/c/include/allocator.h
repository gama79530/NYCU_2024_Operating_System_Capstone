#ifndef LAB6_C_ALLOCATOR_H
#define LAB6_C_ALLOCATOR_H

#include "types.h"

/* Initialize the linker-reserved heap once after enabling the kernel mapping. */
void simple_allocator_init(void);

/* Return an 8-byte-aligned kernel VA, or NULL for zero size or exhaustion. */
void *simple_malloc(size_t size);

/* Heap bounds and cursor are kernel VAs. The end is exclusive. */
uintptr_t simple_allocator_begin(void);
uintptr_t simple_allocator_current(void);
uintptr_t simple_allocator_end(void);
size_t simple_allocator_remaining(void);

#endif
