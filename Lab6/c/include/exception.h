#ifndef LAB6_C_EXCEPTION_H
#define LAB6_C_EXCEPTION_H

/* Shared numeric values passed from the assembly vector stubs to C. */
#define EXCEPTION_ORIGIN_CURRENT_SP0_VALUE   0
#define EXCEPTION_ORIGIN_CURRENT_SPX_VALUE   1
#define EXCEPTION_ORIGIN_LOWER_AARCH64_VALUE 2
#define EXCEPTION_ORIGIN_LOWER_AARCH32_VALUE 3

#define EXCEPTION_CLASS_SYNC_VALUE   0
#define EXCEPTION_CLASS_IRQ_VALUE    1
#define EXCEPTION_CLASS_FIQ_VALUE    2
#define EXCEPTION_CLASS_SERROR_VALUE 3

/* Byte offsets shared with exception.S. The frame size preserves 16-byte SP alignment. */
#define EXCEPTION_FRAME_SIZE             272
#define EXCEPTION_FRAME_REGS_0_1         0
#define EXCEPTION_FRAME_REGS_2_3         16
#define EXCEPTION_FRAME_REGS_4_5         32
#define EXCEPTION_FRAME_REGS_6_7         48
#define EXCEPTION_FRAME_REGS_8_9         64
#define EXCEPTION_FRAME_REGS_10_11       80
#define EXCEPTION_FRAME_REGS_12_13       96
#define EXCEPTION_FRAME_REGS_14_15       112
#define EXCEPTION_FRAME_REGS_16_17       128
#define EXCEPTION_FRAME_REGS_18_19       144
#define EXCEPTION_FRAME_REGS_20_21       160
#define EXCEPTION_FRAME_REGS_22_23       176
#define EXCEPTION_FRAME_REGS_24_25       192
#define EXCEPTION_FRAME_REGS_26_27       208
#define EXCEPTION_FRAME_REGS_28_29       224
#define EXCEPTION_FRAME_REGS_30_SP_EL0   240
#define EXCEPTION_FRAME_SPSR_EL1_ELR_EL1 256

#ifndef __ASSEMBLER__

#include "types.h"

/** Exception origin selected by the vector's execution-state and stack group. */
typedef enum {
    EXCEPTION_ORIGIN_CURRENT_SP0 = EXCEPTION_ORIGIN_CURRENT_SP0_VALUE,
    EXCEPTION_ORIGIN_CURRENT_SPX = EXCEPTION_ORIGIN_CURRENT_SPX_VALUE,
    EXCEPTION_ORIGIN_LOWER_AARCH64 = EXCEPTION_ORIGIN_LOWER_AARCH64_VALUE,
    EXCEPTION_ORIGIN_LOWER_AARCH32 = EXCEPTION_ORIGIN_LOWER_AARCH32_VALUE,
} exception_origin_t;

/** Exception class selected by the vector-table slot. */
typedef enum {
    EXCEPTION_CLASS_SYNC = EXCEPTION_CLASS_SYNC_VALUE,
    EXCEPTION_CLASS_IRQ = EXCEPTION_CLASS_IRQ_VALUE,
    EXCEPTION_CLASS_FIQ = EXCEPTION_CLASS_FIQ_VALUE,
    EXCEPTION_CLASS_SERROR = EXCEPTION_CLASS_SERROR_VALUE,
} exception_class_t;

/** Saved EL1 context. Field order matches exception.S. */
typedef struct {
    uint64_t regs[31];
    uint64_t sp_el0;
    uint64_t spsr_el1;
    uint64_t elr_el1;
} exception_frame_t;

/**
 * Dispatch the register frame saved by an EL1 exception entry stub.
 *
 * @param frame           Saved registers on the current kernel stack.
 * @param origin          Vector group selected by exception level and stack.
 * @param exception_class Synchronous exception, IRQ, FIQ, or SError.
 */
void exception_dispatch(exception_frame_t *frame,
                        exception_origin_t origin,
                        exception_class_t exception_class);

/** Start a program at a mapped EL0 entry address with a 16-byte-aligned user stack. */
__attribute__((noreturn)) void el0_enter(uintptr_t entry, uintptr_t stack_top);

#endif

#endif
