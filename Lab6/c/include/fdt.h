#ifndef LAB6_C_FDT_H
#define LAB6_C_FDT_H

#include "types.h"

typedef enum {
    FDT_SUCCESS = 0,
    FDT_ERROR_INVALID_ARGUMENT = -1,
    FDT_ERROR_INVALID_MAGIC = -2,
    FDT_ERROR_OUT_OF_RANGE = -3,
    FDT_ERROR_INVALID_STRUCTURE = -4,
    FDT_ERROR_NOT_FOUND = -5,
} fdt_error_t;

typedef struct {
    const uint8_t *base;
    size_t total_size;
    const uint8_t *struct_begin;
    const uint8_t *struct_end;
    const char *strings_begin;
    const char *strings_end;
} fdt_t;

/* Convert an fdt_error_t value into a user-facing error string. */
const char *fdt_error_string(fdt_error_t error);

/**
 * Validate a DTB within available_bytes readable bytes at blob.
 * The context and property lookups borrow the caller's buffer.
 */
fdt_error_t fdt_init(fdt_t *fdt, const void *blob, size_t available_bytes);

/* Look up a property by absolute node path and property name. */
fdt_error_t fdt_get_property(const fdt_t *fdt,
                             const char *path,
                             const char *name,
                             const uint8_t **value,
                             size_t *size);

/* Read the first range from a root-level memory node; results are physical addresses. */
fdt_error_t fdt_get_memory_range(const fdt_t *fdt, uintptr_t *begin, uintptr_t *end);

/** Read /chosen linux,initrd-start/end as 32- or 64-bit physical addresses. */
fdt_error_t fdt_get_initramfs_range(const fdt_t *fdt, uintptr_t *begin, uintptr_t *end);

#endif
