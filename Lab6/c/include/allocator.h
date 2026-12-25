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

/**
 * Set up the size classes and allocate the ownership bitmap from the startup heap.
 * Returns false if already initialized, buddy is unavailable, or the bitmap cannot be allocated.
 */
bool kernel_allocator_init(void);

/** Allocate uninitialized memory at an 8-byte-aligned kernel VA, or return NULL on failure. */
void *kernel_malloc(size_t size);

/** Free a live allocation by its original pointer. NULL succeeds and invalid pointers fail. */
bool kernel_free(void *address);

/** Test whether a kernel VA lies in the first page of an allocator-owned buddy block. */
bool kernel_allocator_owns_head_page(const void *address);

#endif
