#ifndef LAB6_C_UTIL_H
#define LAB6_C_UTIL_H

#include "types.h"

/* Order explicit memory accesses system-wide. */
#define data_memory_barrier() asm volatile("dmb sy" ::: "memory")

/* Complete preceding explicit memory accesses before continuing execution. */
#define data_sync_barrier() asm volatile("dsb sy" ::: "memory")

/* Mask asynchronous exceptions and park this CPU indefinitely. */
#define system_halt()                                   \
    {                                                   \
        asm volatile("msr daifset, #0xf" ::: "memory"); \
        do {                                            \
            asm volatile("wfe" ::: "memory");           \
        } while (true);                                 \
    }

/* fill a memory area with value */
void *memset(void *dest, int value, size_t count);

/* Read a 32-bit memory-mapped I/O register. */
uint32_t get32(uintptr_t addr);

/* Write a 32-bit memory-mapped I/O register. */
void put32(uintptr_t addr, uint32_t value);

/* Busy-wait for approximately cycles loop iterations. */
void wait_cycles(uint64_t cycles);


#endif
