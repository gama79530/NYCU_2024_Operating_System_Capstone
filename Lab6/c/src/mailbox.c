#include "mailbox.h"

#include "config.h"
#include "error.h"
#include "peripheral.h"
#include "util.h"

/***** Private constants *****/

/*
 * Mailbox property interface
 * ref: https://github.com/raspberrypi/firmware/wiki/Mailbox-property-interface
 *
 * Buffer contents:
 *     u32: size in bytes, including the end tag
 *     u32: request code / response code
 *     u8 ...: sequence of concatenated tags
 *     u32: end tag
 *     u8 ...: padding
 *
 * Tag format:
 *     u32: tag identifier
 *     u32: value buffer size in bytes
 *     u32: request code / response code
 *     b31 = 0: request, b30-b0: reserved
 *     b31 = 1: response, b30-b0: value length in bytes
 *     u8 ...: value buffer
 *     u8 ...: padding to align to 32 bits
 */
#define MAILBOX_REQUEST          0x00000000
#define MAILBOX_RESPONSE_SUCCESS 0x80000000
#define MAILBOX_RESPONSE_ERROR   0x80000001

/* Channels */
#define MAILBOX_CH_POWER 0
#define MAILBOX_CH_FB    1
#define MAILBOX_CH_VUART 2
#define MAILBOX_CH_VCHIQ 3
#define MAILBOX_CH_LEDS  4
#define MAILBOX_CH_BTNS  5
#define MAILBOX_CH_TOUCH 6
#define MAILBOX_CH_COUNT 7
#define MAILBOX_CH_PROP  8

/* Tags */
#define MAILBOX_TAG_GETFWREVISION 0x00000001  // u32: firmware revision
#define MAILBOX_TAG_GETMODEL      0x00010001  // u32: board model
#define MAILBOX_TAG_GETREVISION   0x00010002  // u32: board revision
#define MAILBOX_TAG_GETMACADDR    0x00010003  // u8 * 6: MAC address in network byte order
#define MAILBOX_TAG_GETSERIAL     0x00010004  // u64: board serial
#define MAILBOX_TAG_GETMEMORY     0x00010005  // u32: base, u32: size
#define MAILBOX_TAG_GETVCMEM      0x00010006  // u32: base, u32: size
#define MAILBOX_TAG_GETCLOCKS     0x00010007  // u32: parent clock id, u32: clock id, repeated

#define MAILBOX_TAG_ALLOCATEFB 0x00040001  // u32: alignment in bytes -> u32: base, u32: size

#define MAILBOX_TAG_GETPHYSICALWH    0x00040003  // u32: width, u32: height
#define MAILBOX_TAG_GETVIRTUALWH     0x00040004  // u32: width, u32: height
#define MAILBOX_TAG_GETDEPTH         0x00040005  // u32: bits per pixel
#define MAILBOX_TAG_GETPIXELORDER    0x00040006  // u32: 0x0=BGR, 0x1=RGB
#define MAILBOX_TAG_GETALPHAMODE     0x00040007  // u32: 0x0=enabled, 0x1=reversed, 0x2=ignored
#define MAILBOX_TAG_GETPITCH         0x00040008  // u32: bytes per line
#define MAILBOX_TAG_GETVIRTUALOFFSET 0x00040009  // u32: x, u32: y
#define MAILBOX_TAG_GETOVERSCAN      0x0004000A
#define MAILBOX_TAG_GETPALETTE       0x0004000B

#define MAILBOX_TAG_REQUEST              0x00000000
#define MAILBOX_TAG_RESPONSE             0x80000000
#define MAILBOX_TAG_RESPONSE_LENGTH_MASK 0x7FFFFFFF
#define MAILBOX_TAG_END                  0x00000000

#define MAILBOX_BUFFER_WORDS 36
#define MAILBOX_ERROR_COUNT (sizeof(mailbox_error_messages) / sizeof(mailbox_error_messages[0]))

/***** Private types *****/

/***** Private data *****/

static volatile uint32_t mailbox_buffer[MAILBOX_BUFFER_WORDS] __attribute__((aligned(16)));
/* Firmware only sees this copy, which stays alive after the caller returns. */
static volatile uint32_t request_buffer[MAILBOX_BUFFER_WORDS] __attribute__((aligned(16)));
static bool mailbox_pending;
static uint32_t pending_request;

static const char *const mailbox_error_messages[] = {
    "Invalid argument or mailbox buffer.",
    "Timed out waiting to write mailbox request.",
    "Timed out waiting for mailbox response.",
    "Firmware rejected the mailbox request.",
    "Firmware returned an invalid tag response.",
};

/***** Private function declarations *****/

/** Preserve the caller's interrupt mask while serializing the shared buffer. */
static uint64_t mailbox_irq_save(void);
static void mailbox_irq_restore(uint64_t state);
/** Send the private copy, converting its kernel VA to a physical address. */
static mailbox_error_t mailbox_property_call(volatile uint32_t *buffer);
/** Wait for the submitted buffer/channel pair without polling indefinitely. */
static mailbox_error_t mailbox_wait_response(uint32_t request);
/** Check header/tag bounds and require an end tag within the static capacity. */
static bool mailbox_buffer_valid(volatile uint32_t *buffer);
/** Validate the first tag response in a property buffer. */
static mailbox_error_t mailbox_validate_tag(volatile uint32_t *buffer, uint32_t value_size);

/***** Function implementations *****/

mailbox_error_t mailbox_get_board_revision(uint32_t *revision)
{
    if (revision == NULL) {
        return MAILBOX_ERROR_INVALID_ARGUMENT;
    }

    uint64_t irq = mailbox_irq_save();
    mailbox_buffer[0] = 7 * sizeof(uint32_t);
    mailbox_buffer[1] = MAILBOX_REQUEST;
    mailbox_buffer[2] = MAILBOX_TAG_GETREVISION;
    mailbox_buffer[3] = sizeof(uint32_t);
    mailbox_buffer[4] = MAILBOX_TAG_REQUEST;
    mailbox_buffer[5] = 0;
    mailbox_buffer[6] = MAILBOX_TAG_END;

    mailbox_error_t error = mailbox_call(MAILBOX_CH_PROP, mailbox_buffer);
    if (error == MAILBOX_SUCCESS) {
        error = mailbox_validate_tag(mailbox_buffer, sizeof(uint32_t));
    }
    if (error == MAILBOX_SUCCESS) {
        *revision = mailbox_buffer[5];
    }
    mailbox_irq_restore(irq);
    return error;
}

mailbox_error_t mailbox_get_arm_memory(uint32_t *base, uint32_t *size)
{
    if (base == NULL || size == NULL) {
        return MAILBOX_ERROR_INVALID_ARGUMENT;
    }

    uint64_t irq = mailbox_irq_save();
    mailbox_buffer[0] = 8 * sizeof(uint32_t);
    mailbox_buffer[1] = MAILBOX_REQUEST;
    mailbox_buffer[2] = MAILBOX_TAG_GETMEMORY;
    mailbox_buffer[3] = 2 * sizeof(uint32_t);
    mailbox_buffer[4] = MAILBOX_TAG_REQUEST;
    mailbox_buffer[5] = 0;
    mailbox_buffer[6] = 0;
    mailbox_buffer[7] = MAILBOX_TAG_END;

    mailbox_error_t error = mailbox_call(MAILBOX_CH_PROP, mailbox_buffer);
    if (error == MAILBOX_SUCCESS) {
        error = mailbox_validate_tag(mailbox_buffer, 2 * sizeof(uint32_t));
    }
    if (error == MAILBOX_SUCCESS) {
        *base = mailbox_buffer[5];
        *size = mailbox_buffer[6];
    }
    mailbox_irq_restore(irq);
    return error;
}

const char *mailbox_error_string(mailbox_error_t error)
{
    if (error >= MAILBOX_SUCCESS) {
        return "Unknown mailbox error.";
    }

    size_t index = error_code_to_index(error);
    if (index >= MAILBOX_ERROR_COUNT) {
        return "Unknown mailbox error.";
    }
    return mailbox_error_messages[index];
}

static bool mailbox_buffer_valid(volatile uint32_t *buffer)
{
    size_t size = buffer[0];
    size_t words = size / sizeof(uint32_t);
    size_t index = 2;

    if (size < 3 * sizeof(uint32_t) || size > sizeof(request_buffer) ||
        size % sizeof(uint32_t) != 0 || buffer[1] != MAILBOX_REQUEST) {
        return false;
    }
    while (index < words) {
        if (buffer[index] == MAILBOX_TAG_END) {
            return true;
        }
        if (words - index < 3) {
            return false;
        }
        size_t value_words = ((size_t) buffer[index + 1] + 3) / sizeof(uint32_t);
        if (value_words > words - index - 3) {
            return false;
        }
        index += 3 + value_words;
    }
    return false;
}

mailbox_error_t mailbox_call(unsigned char channel, volatile uint32_t *buffer)
{
    uint64_t irq = mailbox_irq_save();

    if (channel != MAILBOX_CH_PROP || buffer == NULL || ((uintptr_t) buffer & 15) != 0 ||
        !mailbox_buffer_valid(buffer)) {
        mailbox_irq_restore(irq);
        return MAILBOX_ERROR_INVALID_ARGUMENT;
    }

    if (mailbox_pending) {
        mailbox_error_t error = mailbox_wait_response(pending_request);
        if (error != MAILBOX_SUCCESS) {
            mailbox_irq_restore(irq);
            return error;
        }
        mailbox_pending = false;
    }

    /* Keep the caller's memory independent of firmware's request lifetime. */
    size_t size = buffer[0];
    memcpy((void *) request_buffer, (const void *) buffer, size);
    data_sync_barrier();
    mailbox_error_t error = mailbox_property_call(request_buffer);
    data_sync_barrier();
    if (error == MAILBOX_SUCCESS && request_buffer[1] != MAILBOX_RESPONSE_SUCCESS) {
        error = MAILBOX_ERROR_RESPONSE;
    }

    /* As in Lab 5, copy only the original size, including partial error replies. */
    memcpy((void *) buffer, (const void *) request_buffer, size);
    mailbox_pending = error == MAILBOX_ERROR_READ_TIMEOUT;
    mailbox_irq_restore(irq);
    return error;
}

static mailbox_error_t mailbox_property_call(volatile uint32_t *buffer)
{
    uintptr_t address = (uintptr_t) buffer;

    /* Only the private buffer's non-cacheable RAM direct mapping is converted. */
    if (buffer == NULL || (address & 15) != 0 || address < KERNEL_LINEAR_BASE) {
        return MAILBOX_ERROR_INVALID_ARGUMENT;
    }
    uintptr_t pa = kernel_virt_to_phys(address);
    if (pa > UINT32_MAX || pa >= PA_DEVICE_BASE || sizeof(request_buffer) > PA_DEVICE_BASE - pa) {
        return MAILBOX_ERROR_INVALID_ARGUMENT;
    }

    size_t attempts;
    for (attempts = 0; attempts < CONFIG_MAILBOX_TIMEOUT; attempts++) {
        if ((get32(MAILBOX_WRITE_STATUS) & MAILBOX_STATUS_FULL) == 0) {
            break;
        }
    }
    if (attempts == CONFIG_MAILBOX_TIMEOUT) {
        return MAILBOX_ERROR_WRITE_TIMEOUT;
    }

    data_sync_barrier();
    pending_request = (uint32_t) pa | MAILBOX_CH_PROP;
    put32(MAILBOX_WRITE, pending_request);
    return mailbox_wait_response(pending_request);
}

static mailbox_error_t mailbox_wait_response(uint32_t request)
{
    for (size_t attempts = 0; attempts < CONFIG_MAILBOX_TIMEOUT; attempts++) {
        if ((get32(MAILBOX_STATUS) & MAILBOX_STATUS_EMPTY) != 0) {
            continue;
        }
        if (get32(MAILBOX_READ) != request) {
            continue;
        }
        data_sync_barrier();
        return MAILBOX_SUCCESS;
    }
    return MAILBOX_ERROR_READ_TIMEOUT;
}

static mailbox_error_t mailbox_validate_tag(volatile uint32_t *buffer, uint32_t value_size)
{
    uint32_t response = buffer[4];
    uint32_t response_size = response & MAILBOX_TAG_RESPONSE_LENGTH_MASK;

    if ((response & MAILBOX_TAG_RESPONSE) == 0 ||
        response_size < value_size || response_size > buffer[3]) {
        return MAILBOX_ERROR_TAG_RESPONSE;
    }
    return MAILBOX_SUCCESS;
}

static uint64_t mailbox_irq_save(void)
{
    uint64_t state;
    __asm__ volatile("mrs %0, daif\nmsr daifset, #2" : "=r"(state) : : "memory");
    return state;
}

static void mailbox_irq_restore(uint64_t state)
{
    __asm__ volatile("msr daif, %0" : : "r"(state) : "memory");
}
