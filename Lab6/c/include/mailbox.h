#ifndef LAB6_C_MAILBOX_H
#define LAB6_C_MAILBOX_H

#include "types.h"

typedef enum {
    MAILBOX_SUCCESS = 0,
    MAILBOX_ERROR_INVALID_ARGUMENT = -1,
    MAILBOX_ERROR_WRITE_TIMEOUT = -2,
    MAILBOX_ERROR_READ_TIMEOUT = -3,
    MAILBOX_ERROR_RESPONSE = -4,
    MAILBOX_ERROR_TAG_RESPONSE = -5,
} mailbox_error_t;

/** Send a property-channel (8) message and copy the response back into buffer.
 * Buffer must be CPU-accessible, 16-byte aligned, and contain a complete tag
 * sequence within buffer[0] bytes. The temporary static copy accepts at most
 * 144 bytes; larger messages return MAILBOX_ERROR_INVALID_ARGUMENT.
 * IRQ is masked during the bounded transaction on the single active core.
 * The private copy uses non-cacheable kernel RAM, with its physical address
 * sent to firmware. A response timeout retains that copy until a later call
 * drains the late reply; the caller's buffer is never retained. */
mailbox_error_t mailbox_call(unsigned char channel, volatile uint32_t *buffer);

/** Query the board revision through the mailbox property interface. */
mailbox_error_t mailbox_get_board_revision(uint32_t *revision);

/** Query ARM memory; base and size are physical byte quantities, not kernel VAs. */
mailbox_error_t mailbox_get_arm_memory(uint32_t *base, uint32_t *size);

/** Convert a mailbox result into a user-facing error message. */
const char *mailbox_error_string(mailbox_error_t error);

#endif
