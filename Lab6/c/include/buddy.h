#ifndef LAB6_C_BUDDY_H
#define LAB6_C_BUDDY_H

#include "fdt.h"
#include "types.h"

typedef struct {
    uintptr_t begin;
    uintptr_t end;
} physical_range_t;

/** Read the first physical RAM range as [begin, end) from the platform memory node. */
fdt_error_t buddy_read_range_from_fdt(const fdt_t *fdt, uintptr_t *begin, uintptr_t *end);

/**
 * Initialize buddy from a half-open physical RAM range and boot reservations.
 * Uses the startup heap for frame metadata. Include the heap in reserved.
 * Returns false if already initialized, the ranges are invalid, or metadata cannot be allocated.
 */
bool buddy_init(physical_range_t ram, const physical_range_t *reserved, size_t reserved_count);

/** Return whether buddy initialization completed successfully. */
bool buddy_is_ready(void);

/** Return the inclusive physical start of the managed RAM range. */
uintptr_t buddy_begin_pa(void);

/** Return the exclusive physical end of the managed RAM range. */
uintptr_t buddy_end_pa(void);

/** Allocate 2^order contiguous pages and return their kernel VA, or NULL on failure. */
void *buddy_alloc_order(size_t order);

/** Free and coalesce a block by its base kernel VA. Return false if the block is invalid. */
bool buddy_free_pages(void *base_va);

/** Count free blocks of exactly this order. Return zero if unavailable or out of range. */
size_t buddy_free_block_count(size_t order);

#endif
