#include "exception.h"
#include "printf.h"
#include "util.h"

/***** Private constants *****/

#define ESR_EL1_EC_SHIFT 26
#define ESR_EL1_EC_MASK 0x3f
#define ESR_EL1_EC_SVC64 0x15

/***** Private types *****/

/***** Private data *****/

/***** Private function declarations *****/

/* Read the syndrome register for the exception currently being handled. */
static uint64_t read_esr_el1(void);

/* Convert an exception origin enum into a compact debug string. */
static const char *exception_origin_name(exception_origin_t origin);

/*
 * Dispatch an exception after the assembly stub has saved the full frame.
 *
 * origin identifies which vector table group was used, and exception_class
 * identifies sync, IRQ, FIQ, or SError.
 */
void exception_dispatch(exception_frame_t *frame,
                        exception_origin_t origin,
                        exception_class_t exception_class);

/* Dispatch synchronous exceptions. */
static void dispatch_sync_exception(exception_frame_t *frame, exception_origin_t origin);

/* Dispatch IRQ exceptions. */
static void dispatch_irq_exception(exception_frame_t *frame, exception_origin_t origin);

/* Dispatch FIQ exceptions. */
static void dispatch_fiq_exception(exception_frame_t *frame, exception_origin_t origin);

/* Dispatch SError exceptions. */
static void dispatch_serror_exception(exception_frame_t *frame, exception_origin_t origin);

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

static void dispatch_sync_exception(exception_frame_t *frame, exception_origin_t origin)
{
    uint64_t esr = read_esr_el1();
    uint64_t ec = (esr >> ESR_EL1_EC_SHIFT) & ESR_EL1_EC_MASK;

    switch (ec) {
    case ESR_EL1_EC_SVC64:
        printf("svc sync exception\n");
        break;
    default:
        printf(
            "Unhandled sync exception from %s: "
            "esr=0x%08x%08x, elr=0x%08x%08x\n",
            exception_origin_name(origin), (unsigned int) (esr >> 32), (unsigned int) esr,
            (unsigned int) (frame->elr_el1 >> 32), (unsigned int) frame->elr_el1);
        system_halt();
        break;
    }

    system_halt();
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

static uint64_t read_esr_el1(void)
{
    uint64_t value;

    asm volatile("mrs %0, esr_el1" : "=r"(value));
    return value;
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
