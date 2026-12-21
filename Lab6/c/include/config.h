#ifndef LAB6_C_CONFIG_H
#define LAB6_C_CONFIG_H

#include "arm_v8.h"

/* Address constants are kernel virtual addresses unless prefixed with PA_. */

/* Platform physical addresses and memory size. */
#define PA_DEVICE_BASE   0x3F000000
#define PHYS_MEMORY_SIZE 0x40000000  // 1 GiB

/* Kernel image and linear mapping: kernel VA = physical address + linear base. */
#define PA_KERNEL_LOAD_BASE 0x80000
#define KERNEL_LINEAR_BASE  0xffff000000000000
#define KERNEL_BASE         (KERNEL_LINEAR_BASE + PA_KERNEL_LOAD_BASE)

/* Translation-table geometry: 4 KiB tables, 512 entries, 2 MiB L2 blocks. */
#define PAGE_SHIFT 12
#define PAGE_SIZE  (1 << PAGE_SHIFT)

#define PT_INDEX_BITS 9
#define PT_INDEX_MASK ((1 << PT_INDEX_BITS) - 1)

#define PTE_SHIFT PAGE_SHIFT
#define PMD_SHIFT (PTE_SHIFT + PT_INDEX_BITS)
#define PUD_SHIFT (PMD_SHIFT + PT_INDEX_BITS)
#define PGD_SHIFT (PUD_SHIFT + PT_INDEX_BITS)

#define PMD_BLOCK_SHIFT (PAGE_SHIFT + PT_INDEX_BITS)
#define PMD_BLOCK_SIZE  (1 << PMD_BLOCK_SHIFT)

/* Initial stack occupies [bottom, top), immediately below the loaded image. */
#define KERNEL_STACK_SIZE      0x4000  // 16 KiB
#define PA_KERNEL_STACK_TOP    PA_KERNEL_LOAD_BASE
#define PA_KERNEL_STACK_BOTTOM (PA_KERNEL_STACK_TOP - KERNEL_STACK_SIZE)
#define KERNEL_STACK_TOP       (KERNEL_LINEAR_BASE + PA_KERNEL_STACK_TOP)
#define KERNEL_STACK_BOTTOM    (KERNEL_LINEAR_BASE + PA_KERNEL_STACK_BOTTOM)

/* Linker-reserved startup heap and minimum alignment of its allocations. */
#define CONFIG_SIMPLE_ALLOCATOR_SIZE      0x100000
#define CONFIG_SIMPLE_ALLOCATOR_ALIGNMENT 8

#define CONFIG_BUDDY_MAX_ORDER 15

/* EL1 entry state and memory attributes. */
#define HCR_EL2_VALUE HCR_EL2_RW_AARCH64

#define SPSR_EL2_VALUE (SPSR_EL2_MODE_EL1H | SPSR_EL2_DAIF_MASKED)

#define MAIR_EL1_VALUE                                                                             \
    ((MAIR_EL1_DEVICE_nGnRnE << (8 * MAIR_EL1_DEVICE_nGnRnE_IDX)) |                                \
     (MAIR_EL1_NORMAL_NC << (8 * MAIR_EL1_NORMAL_NC_IDX)))

#define SCTLR_EL1_VALUE                                                                            \
    (SCTLR_EL1_EE_LITTLE_ENDIAN | SCTLR_EL1_EOE_LITTLE_ENDIAN | SCTLR_EL1_I_CACHE_DISABLED |       \
     SCTLR_EL1_CACHE_DISABLED | SCTLR_EL1_MMU_ENABLED)

/* armv8_a_architecture_reference_manual.pdf: D8.2.82, p2038 */
#define TCR_T0SZ      (64 - 48)          // bits [5:0], region size 2^48 bytes (256 TiB)
#define TCR_TG0       (0 << 14)          // bits [15:14], 4 KiB granule size
#define TCR_T1SZ      ((64 - 48) << 16)  // bits [21:16], region size 2^48 bytes (256 TiB)
#define TCR_TG1       (0x2UL << 30)      // bits [31:30], 4 KiB granule size
#define TCR_EL1_VALUE (TCR_T0SZ | TCR_TG0 | TCR_T1SZ | TCR_TG1)

/* Shell input limits include room for the line's terminating null byte. */
#define CONFIG_SHELL_BUFFER_SIZE 128
#define CONFIG_SHELL_MAX_ARGS    8

#if CONFIG_SHELL_BUFFER_SIZE < 2
#error "CONFIG_SHELL_BUFFER_SIZE must be at least 2"
#endif

#if CONFIG_SHELL_MAX_ARGS < 1
#error "CONFIG_SHELL_MAX_ARGS must be at least 1"
#endif

/* Mailbox polling is bounded; this is an iteration limit, not a time duration. */
#ifndef CONFIG_MAILBOX_TIMEOUT
#define CONFIG_MAILBOX_TIMEOUT 1000000
#endif

#if CONFIG_MAILBOX_TIMEOUT < 1
#error "CONFIG_MAILBOX_TIMEOUT must be at least 1"
#endif

/* Bound the parser's node stack without allocating memory during early boot. */
#define CONFIG_FDT_MAX_DEPTH 32

#if CONFIG_FDT_MAX_DEPTH < 1
#error "CONFIG_FDT_MAX_DEPTH must be at least 1"
#endif

/* Watchdog delay in hardware ticks; the time field is 20 bits wide. */
#ifndef CONFIG_REBOOT_TICKS
#define CONFIG_REBOOT_TICKS 100
#endif

#if CONFIG_REBOOT_TICKS < 1 || CONFIG_REBOOT_TICKS > 0x000FFFFF
#error "CONFIG_REBOOT_TICKS must fit the watchdog time field"
#endif

#endif
