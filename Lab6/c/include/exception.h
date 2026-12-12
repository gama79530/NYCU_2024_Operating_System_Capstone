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

/** Saved EL1 context; field order and padding match exception.S exactly. */
typedef struct {
    uint64_t regs[31];
    uint64_t reserved;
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

#endif

#endif
