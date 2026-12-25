#ifndef LAB6_C_UTIL_H
#define LAB6_C_UTIL_H

#include "config.h"
#include "types.h"

/** Recover the enclosing object from a pointer to one of its members. */
#define container_of(ptr, type, member) ((type *) ((uint8_t *) (ptr) - offsetof(type, member)))

/** Order explicit memory accesses system-wide. */
#define data_memory_barrier() __asm__ volatile("dmb sy" ::: "memory")

/** Complete preceding explicit memory accesses before continuing execution. */
#define data_sync_barrier() __asm__ volatile("dsb sy" ::: "memory")

/** Mask asynchronous exceptions and park this CPU indefinitely. */
#define system_halt()                                                                              \
    {                                                                                              \
        __asm__ volatile("msr daifset, #0xf" ::: "memory");                                            \
        do {                                                                                       \
            __asm__ volatile("wfe" ::: "memory");                                                      \
        } while (true);                                                                            \
    }

/**
 * Round value upward to an alignment boundary; alignment must be a nonzero power of two.
 * The addition must not overflow.
 */
static inline uintptr_t align_up(uintptr_t value, uintptr_t alignment)
{
    return (value + alignment - 1) & ~(alignment - 1);
}

/** Round value downward; alignment must be a nonzero power of two. */
static inline uintptr_t align_down(uintptr_t value, uintptr_t alignment)
{
    return value & ~(alignment - 1);
}

/** Read a big-endian 32-bit integer without requiring pointer alignment. */
static inline uint32_t read_be32(const void *ptr)
{
    const uint8_t *bytes = ptr;

    return ((uint32_t) bytes[0] << 24) | ((uint32_t) bytes[1] << 16) |
           ((uint32_t) bytes[2] << 8) | (uint32_t) bytes[3];
}

/**
 * Convert a VA in the kernel linear mapping to its PA.
 * Requires a mapped kernel VA; does not walk page tables or translate user VAs.
 */
static inline uintptr_t kernel_virt_to_phys(uintptr_t va)
{
    return va - KERNEL_LINEAR_BASE;
}

/**
 * Convert a PA below PHYS_MEMORY_SIZE to its kernel linear VA.
 * The kernel mapping must be active before the returned VA is dereferenced.
 */
static inline uintptr_t kernel_phys_to_virt(uintptr_t pa)
{
    return pa + KERNEL_LINEAR_BASE;
}

/** Fill count bytes at dest with the low byte of value; return dest. */
void *memset(void *dest, int value, size_t count);

/** Copy size bytes between non-overlapping memory regions; return dest. */
void *memcpy(void *dest, const void *src, size_t size);

/** Read an aligned 32-bit memory-mapped I/O register. */
uint32_t get32(uintptr_t addr);

/** Write an aligned 32-bit memory-mapped I/O register. */
void put32(uintptr_t addr, uint32_t value);

/** Busy-wait for cycles loop iterations; this is not a calibrated time delay. */
void wait_cycles(uint64_t cycles);

#endif
