#ifndef LAB6_C_UTIL_H
#define LAB6_C_UTIL_H

#include "types.h"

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

/** Fill count bytes at dest with the low byte of value; return dest. */
void *memset(void *dest, int value, size_t count);

/** Read an aligned 32-bit memory-mapped I/O register. */
uint32_t get32(uintptr_t addr);

/** Write an aligned 32-bit memory-mapped I/O register. */
void put32(uintptr_t addr, uint32_t value);

/** Busy-wait for cycles loop iterations; this is not a calibrated time delay. */
void wait_cycles(uint64_t cycles);

#endif
