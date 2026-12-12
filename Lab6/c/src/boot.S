#include "arm_v8.h"
#include "config.h"

/*
 *  Procedure Call Standard
 *  ref: https://developer.arm.com/documentation/102374/0102/Procedure-Call-Standard
 *  - Parameter and Result Registers (X0-X7)
 *  - Corruptible Registers (X9-X15)
 *  - Callee-saved Registers (X19-X28)
 *  - Registers with a special purpose (X8, X16-X18, X29 [FP], X30 [LR])
 */
.section ".text.boot"

/*
 * Kernel entry point from firmware, bootloader, or QEMU.
 *
 * Keep only core 0 active, enter EL1 when starting from EL2, install the EL1
 * vector table, clear BSS, and call the C kernel entry.
 */
.global _start
.type _start, %function
_start:
    /* Keep the firmware or bootloader-provided DTB pointer for C code. */
    mov     x19, x0

    /* Only core 0 enters the kernel. */
    mrs     x0, mpidr_el1                        // D8.2.65, p1998
    and     x0, x0, #0xff
    cbnz    x0, hang

el2_entry:
    /* Not at EL2 */
    mrs     x0, CurrentEL                        // C4.3.1, p252
    lsr     x0, x0, #2
    cmp     x0, #2
    bne     el1_entry

    /* Run the lower exception level in AArch64. */
    ldr     x0, =HCR_EL2_VALUE
    msr     hcr_el2, x0                          // D8.2.32, p1923

    /* Return to EL1h with DAIF masked. */
    ldr     x0, =SPSR_EL2_VALUE
    msr     spsr_el2, x0                         // C4.3.18, p283
    adr     x0, el1_entry
    msr     elr_el2, x0                          // C4.3.6, p259
    eret

el1_entry:
    /* Not at EL1 */
    mrs     x0, CurrentEL                        // C4.3.1, p252
    lsr     x0, x0, #2
    cmp     x0, #1
    bne     hang

    /* Temporarily setup sp with physical address for the subsequent function call */
    ldr     x0, =PA_KERNEL_STACK_TOP
    mov     sp, x0

    /* clear four page tables */
    adrp    x0, TABLE_CLEAN_DEST
    mov     x1, xzr
    ldr     x2, =TABLE_CLEAN_SIZE
    bl      memset

    /* initialize kernel page tables */
    adrp    x0, KERNEL_PGD
    adrp    x1, KERNEL_PUD
    adrp    x2, KERNEL_PMD
    bl      init_kernel_tables

    /* reset TLB */
    dsb     sy
    tlbi    vmalle1
    dsb     sy
    isb

    /* enable MMU */
    ldr     x0, =SCTLR_EL1_VALUE
    msr     sctlr_el1, x0
    isb

    /* enter high VA */
    ldr     x0, =kernel_entry
    br      x0

kernel_entry:
    /* The stack grows downward from the kernel load address. */
    ldr     x0, =KERNEL_STACK_TOP
    mov     sp, x0

    /* Install the EL1 exception vector table before entering C code. */
    ldr     x0, =vector_table_el1
    msr     vbar_el1, x0                         // D8.2.96, p2065
    isb

    /* uninstall ttbr0_el1 */
    ldr     x0, =PA_EMPTY_PGD
    msr     ttbr0_el1, x0
    isb
    tlbi    vmalle1
    dsb     sy
    isb

    /* clear bss section */
    ldr     x0, =BSS_BASE
    mov     x1, xzr
    ldr     x2, =BSS_SIZE
    bl      memset

    /* step into C kerenl main */
    mov     x0, x19                              // pass the dtb pointer
    bl      main

/* Park unsupported cores or impossible boot states. */
hang:
    wfe
    b       hang

.size _start, . - _start
