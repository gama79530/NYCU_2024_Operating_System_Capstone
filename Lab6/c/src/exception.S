#include "exception.h"
#include "arm_v8.h"

.section ".text"

// Emit one 0x80-byte vector entry that branches to target.
.macro vector_entry target
    .align 7
    b       \target
.endm

// Mask asynchronous exceptions before saving the interrupted register context.
.macro save_exception_frame
    msr     daifset, #0xf
    sub     sp, sp, #EXCEPTION_FRAME_SIZE

    stp     x0, x1, [sp, #EXCEPTION_FRAME_REGS_0_1]
    stp     x2, x3, [sp, #EXCEPTION_FRAME_REGS_2_3]
    stp     x4, x5, [sp, #EXCEPTION_FRAME_REGS_4_5]
    stp     x6, x7, [sp, #EXCEPTION_FRAME_REGS_6_7]
    stp     x8, x9, [sp, #EXCEPTION_FRAME_REGS_8_9]
    stp     x10, x11, [sp, #EXCEPTION_FRAME_REGS_10_11]
    stp     x12, x13, [sp, #EXCEPTION_FRAME_REGS_12_13]
    stp     x14, x15, [sp, #EXCEPTION_FRAME_REGS_14_15]
    stp     x16, x17, [sp, #EXCEPTION_FRAME_REGS_16_17]
    stp     x18, x19, [sp, #EXCEPTION_FRAME_REGS_18_19]
    stp     x20, x21, [sp, #EXCEPTION_FRAME_REGS_20_21]
    stp     x22, x23, [sp, #EXCEPTION_FRAME_REGS_22_23]
    stp     x24, x25, [sp, #EXCEPTION_FRAME_REGS_24_25]
    stp     x26, x27, [sp, #EXCEPTION_FRAME_REGS_26_27]
    stp     x28, x29, [sp, #EXCEPTION_FRAME_REGS_28_29]
    mrs     x0, sp_el0
    stp     x30, x0, [sp, #EXCEPTION_FRAME_REGS_30_SP_EL0]

    mrs     x0, spsr_el1
    mrs     x1, elr_el1
    stp     x0, x1, [sp, #EXCEPTION_FRAME_SPSR_EL1_ELR_EL1]
.endm

// Build an assembly entry stub for one vector origin and exception class.
.macro exception_entry label, origin, class
\label:
    save_exception_frame
    mov     x0, sp
    mov     x1, #\origin
    mov     x2, #\class
    bl      exception_dispatch
    b       restore_exception_frame
.endm

/*
 * EL1 exception vector table.
 *
 * VBAR_EL1 requires a 2 KiB-aligned base; each slot is 128 bytes apart.
 * Each entry branches to a stub that saves the frame and calls the C dispatcher.
 */
.align 11
.global vector_table_el1
.type vector_table_el1, %function
vector_table_el1:
    // Current EL with SP_EL0.
    vector_entry current_sp0_sync_entry
    vector_entry current_sp0_irq_entry
    vector_entry current_sp0_fiq_entry
    vector_entry current_sp0_serror_entry

    // Current EL with SP_ELx.
    vector_entry current_spx_sync_entry
    vector_entry current_spx_irq_entry
    vector_entry current_spx_fiq_entry
    vector_entry current_spx_serror_entry

    // Lower EL using AArch64.
    vector_entry lower_aarch64_sync_entry
    vector_entry lower_aarch64_irq_entry
    vector_entry lower_aarch64_fiq_entry
    vector_entry lower_aarch64_serror_entry

    // Lower EL using AArch32.
    vector_entry lower_aarch32_sync_entry
    vector_entry lower_aarch32_irq_entry
    vector_entry lower_aarch32_fiq_entry
    vector_entry lower_aarch32_serror_entry
.size vector_table_el1, . - vector_table_el1


/*
 * Generate one entry stub for each vector-table slot.
 *
 * Each exception_entry invocation expands into a label plus the common
 * save/dispatch/restore path. The origin and class constants let the C
 * dispatcher distinguish which vector slot was taken without duplicating
 * handler logic in assembly.
 */
exception_entry current_sp0_sync_entry, EXCEPTION_ORIGIN_CURRENT_SP0_VALUE, EXCEPTION_CLASS_SYNC_VALUE
exception_entry current_sp0_irq_entry, EXCEPTION_ORIGIN_CURRENT_SP0_VALUE, EXCEPTION_CLASS_IRQ_VALUE
exception_entry current_sp0_fiq_entry, EXCEPTION_ORIGIN_CURRENT_SP0_VALUE, EXCEPTION_CLASS_FIQ_VALUE
exception_entry current_sp0_serror_entry, EXCEPTION_ORIGIN_CURRENT_SP0_VALUE, EXCEPTION_CLASS_SERROR_VALUE

exception_entry current_spx_sync_entry, EXCEPTION_ORIGIN_CURRENT_SPX_VALUE, EXCEPTION_CLASS_SYNC_VALUE
exception_entry current_spx_irq_entry, EXCEPTION_ORIGIN_CURRENT_SPX_VALUE, EXCEPTION_CLASS_IRQ_VALUE
exception_entry current_spx_fiq_entry, EXCEPTION_ORIGIN_CURRENT_SPX_VALUE, EXCEPTION_CLASS_FIQ_VALUE
exception_entry current_spx_serror_entry, EXCEPTION_ORIGIN_CURRENT_SPX_VALUE, EXCEPTION_CLASS_SERROR_VALUE

exception_entry lower_aarch64_sync_entry, EXCEPTION_ORIGIN_LOWER_AARCH64_VALUE, EXCEPTION_CLASS_SYNC_VALUE
exception_entry lower_aarch64_irq_entry, EXCEPTION_ORIGIN_LOWER_AARCH64_VALUE, EXCEPTION_CLASS_IRQ_VALUE
exception_entry lower_aarch64_fiq_entry, EXCEPTION_ORIGIN_LOWER_AARCH64_VALUE, EXCEPTION_CLASS_FIQ_VALUE
exception_entry lower_aarch64_serror_entry, EXCEPTION_ORIGIN_LOWER_AARCH64_VALUE, EXCEPTION_CLASS_SERROR_VALUE

exception_entry lower_aarch32_sync_entry, EXCEPTION_ORIGIN_LOWER_AARCH32_VALUE, EXCEPTION_CLASS_SYNC_VALUE
exception_entry lower_aarch32_irq_entry, EXCEPTION_ORIGIN_LOWER_AARCH32_VALUE, EXCEPTION_CLASS_IRQ_VALUE
exception_entry lower_aarch32_fiq_entry, EXCEPTION_ORIGIN_LOWER_AARCH32_VALUE, EXCEPTION_CLASS_FIQ_VALUE
exception_entry lower_aarch32_serror_entry, EXCEPTION_ORIGIN_LOWER_AARCH32_VALUE, EXCEPTION_CLASS_SERROR_VALUE


// Restore exception_frame_t and return to the interrupted context.
restore_exception_frame:
    ldp     x0, x1, [sp, #EXCEPTION_FRAME_SPSR_EL1_ELR_EL1]
    msr     elr_el1, x1
    msr     spsr_el1, x0

    ldp     x30, x0, [sp, #EXCEPTION_FRAME_REGS_30_SP_EL0]
    msr     sp_el0, x0
    ldp     x28, x29, [sp, #EXCEPTION_FRAME_REGS_28_29]
    ldp     x26, x27, [sp, #EXCEPTION_FRAME_REGS_26_27]
    ldp     x24, x25, [sp, #EXCEPTION_FRAME_REGS_24_25]
    ldp     x22, x23, [sp, #EXCEPTION_FRAME_REGS_22_23]
    ldp     x20, x21, [sp, #EXCEPTION_FRAME_REGS_20_21]
    ldp     x18, x19, [sp, #EXCEPTION_FRAME_REGS_18_19]
    ldp     x16, x17, [sp, #EXCEPTION_FRAME_REGS_16_17]
    ldp     x14, x15, [sp, #EXCEPTION_FRAME_REGS_14_15]
    ldp     x12, x13, [sp, #EXCEPTION_FRAME_REGS_12_13]
    ldp     x10, x11, [sp, #EXCEPTION_FRAME_REGS_10_11]
    ldp     x8, x9, [sp, #EXCEPTION_FRAME_REGS_8_9]
    ldp     x6, x7, [sp, #EXCEPTION_FRAME_REGS_6_7]
    ldp     x4, x5, [sp, #EXCEPTION_FRAME_REGS_4_5]
    ldp     x2, x3, [sp, #EXCEPTION_FRAME_REGS_2_3]
    ldp     x0, x1, [sp, #EXCEPTION_FRAME_REGS_0_1]

    add     sp, sp, #EXCEPTION_FRAME_SIZE
    eret

// x0 is the user entry address and x1 is the top of the user stack.
.global el0_enter
.type el0_enter, %function
el0_enter:
    msr     elr_el1, x0
    msr     sp_el0, x1
    mov     x2, #(SPSR_EL1_MODE_EL0T | SPSR_EL1_DAIF_MASKED)
    msr     spsr_el1, x2

    // Clear the kernel registers before entering EL0.
    .irp reg, x0,x1,x2,x3,x4,x5,x6,x7,x8,x9,x10,x11,x12,x13,x14,x15,x16,x17,x18,x19,x20,x21,x22,x23,x24,x25,x26,x27,x28,x29,x30
    mov     \reg, xzr
    .endr
    eret
.size el0_enter, . - el0_enter
