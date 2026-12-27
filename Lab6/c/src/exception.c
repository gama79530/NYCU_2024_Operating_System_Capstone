#include "exception.h"
#include "printf.h"
#include "util.h"

/***** Private constants *****/

#define ESR_EL1_EC_SHIFT 26
#define ESR_EL1_EC_MASK  0x3f
#define ESR_EL1_EC_SVC64 0x15
#define ESR_EL1_EC_IABT_LOWER 0x20
#define ESR_EL1_EC_IABT_SAME  0x21
#define ESR_EL1_EC_DABT_LOWER 0x24
#define ESR_EL1_EC_DABT_SAME  0x25

/***** Private types *****/

_Static_assert(sizeof(exception_frame_t) == EXCEPTION_FRAME_SIZE,
               "Exception frame size must match exception.S");
_Static_assert(offsetof(exception_frame_t, regs[30]) == EXCEPTION_FRAME_REGS_30_SP_EL0,
               "x30 offset must match exception.S");
_Static_assert(offsetof(exception_frame_t, sp_el0) ==
                   EXCEPTION_FRAME_REGS_30_SP_EL0 + sizeof(uint64_t),
               "SP_EL0 offset must match exception.S");
_Static_assert(offsetof(exception_frame_t, spsr_el1) == EXCEPTION_FRAME_SPSR_EL1_ELR_EL1,
               "SPSR_EL1 offset must match exception.S");
_Static_assert(offsetof(exception_frame_t, elr_el1) ==
                   EXCEPTION_FRAME_SPSR_EL1_ELR_EL1 + sizeof(uint64_t),
               "ELR_EL1 offset must match exception.S");

/***** Private data *****/

/***** Private function declarations *****/

/** Print the EL0 SVC #0 argument or report a synchronous fault. */
static void dispatch_sync_exception(const exception_frame_t *frame, exception_origin_t origin);

/** Print the fault syndrome, address, and saved program counter. */
static void report_sync_fault(const exception_frame_t *frame, exception_origin_t origin,
                              uint64_t esr, uint64_t ec);

/** Read the syndrome register for the synchronous exception being handled. */
static uint64_t read_esr_el1(void);

/** Report an unexpected IRQ and halt. */
static void dispatch_irq_exception(exception_frame_t *frame, exception_origin_t origin);

/** Report an unexpected FIQ and halt. */
static void dispatch_fiq_exception(exception_frame_t *frame, exception_origin_t origin);

/** Report an unexpected SError and halt. */
static void dispatch_serror_exception(exception_frame_t *frame, exception_origin_t origin);

/** Convert the vector's origin group to a diagnostic name. */
static const char *exception_origin_name(exception_origin_t origin);

/***** Function implementations *****/

void exception_dispatch(exception_frame_t *frame,
                        exception_origin_t origin,
                        exception_class_t exception_class)
{
    switch (exception_class) {
    case EXCEPTION_CLASS_SYNC:
        dispatch_sync_exception(frame, origin);
        break;
    case EXCEPTION_CLASS_IRQ:
        dispatch_irq_exception(frame, origin);
        break;
    case EXCEPTION_CLASS_FIQ:
        dispatch_fiq_exception(frame, origin);
        break;
    case EXCEPTION_CLASS_SERROR:
        dispatch_serror_exception(frame, origin);
        break;
    default:
        printf("Unhandled exception class: %u\n", (uint32_t) exception_class);
        break;
    }
}

static void dispatch_sync_exception(const exception_frame_t *frame, exception_origin_t origin)
{
    uint64_t esr = read_esr_el1();
    uint64_t ec = (esr >> ESR_EL1_EC_SHIFT) & ESR_EL1_EC_MASK;

    if (origin == EXCEPTION_ORIGIN_LOWER_AARCH64 && ec == ESR_EL1_EC_SVC64 &&
        (uint16_t) esr == 0) {
        printf("SVC #0 from EL0: x0 = %u\n", (unsigned int) frame->regs[0]);
        return;
    }

    report_sync_fault(frame, origin, esr, ec);
    system_halt();
}

static void report_sync_fault(const exception_frame_t *frame, exception_origin_t origin,
                              uint64_t esr, uint64_t ec)
{
    printf("Unhandled sync exception from %s: esr=0x%08x%08x, elr=0x%08x%08x",
           exception_origin_name(origin), (unsigned int) (esr >> 32), (unsigned int) esr,
           (unsigned int) (frame->elr_el1 >> 32), (unsigned int) frame->elr_el1);

    if (ec == ESR_EL1_EC_IABT_LOWER || ec == ESR_EL1_EC_IABT_SAME ||
        ec == ESR_EL1_EC_DABT_LOWER || ec == ESR_EL1_EC_DABT_SAME) {
        uint64_t far;

        __asm__ volatile("mrs %0, far_el1" : "=r"(far));
        printf(", far=0x%08x%08x", (unsigned int) (far >> 32), (unsigned int) far);
    }
    printf("\n");
}

static uint64_t read_esr_el1(void)
{
    uint64_t value;

    __asm__ volatile("mrs %0, esr_el1" : "=r"(value));
    return value;
}

static void dispatch_irq_exception(exception_frame_t *frame, exception_origin_t origin)
{
    printf("Unhandled IRQ from %s\n", exception_origin_name(origin));
    system_halt();
}

static void dispatch_fiq_exception(exception_frame_t *frame, exception_origin_t origin)
{
    printf("Unhandled FIQ from %s\n", exception_origin_name(origin));
    system_halt();
}

static void dispatch_serror_exception(exception_frame_t *frame, exception_origin_t origin)
{
    printf("Unhandled SError from %s\n", exception_origin_name(origin));
    system_halt();
}

static const char *exception_origin_name(exception_origin_t origin)
{
    switch (origin) {
    case EXCEPTION_ORIGIN_CURRENT_SP0:
        return "current_sp0";
    case EXCEPTION_ORIGIN_CURRENT_SPX:
        return "current_spx";
    case EXCEPTION_ORIGIN_LOWER_AARCH64:
        return "lower_aarch64";
    case EXCEPTION_ORIGIN_LOWER_AARCH32:
        return "lower_aarch32";
    default:
        return "unknown";
    }
}
