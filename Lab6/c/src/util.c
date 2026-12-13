#include "util.h"

/***** Private constants *****/

/***** Private types *****/

/* Word accesses must be allowed to alias any source or destination object. */
typedef uint64_t memory_word_t __attribute__((__may_alias__));

/***** Private data *****/

/***** Private function declarations *****/

/***** Function implementations *****/

void *memcpy(void *dest, const void *src, size_t size)
{
    uint8_t *destination = dest;
    const uint8_t *source = src;

    /* Equal offsets allow both pointers to reach an 8-byte boundary together. */
    if ((((uintptr_t) destination ^ (uintptr_t) source) & (sizeof(memory_word_t) - 1)) == 0) {
        while (size > 0 && ((uintptr_t) destination & (sizeof(memory_word_t) - 1)) != 0) {
            *destination++ = *source++;
            size--;
        }
        while (size >= sizeof(memory_word_t)) {
            *(memory_word_t *) destination = *(const memory_word_t *) source;
            destination += sizeof(memory_word_t);
            source += sizeof(memory_word_t);
            size -= sizeof(memory_word_t);
        }
    }

    /* Handle trailing bytes or pointers with different alignment offsets. */
    while (size > 0) {
        *destination++ = *source++;
        size--;
    }
    return dest;
}

void *memset(void *dest, int value, size_t count)
{
    unsigned char *bytes = dest;
    unsigned char byte = (unsigned char) value;

    /* Reach an 8-byte boundary before using word stores. */
    while (count > 0 && ((uintptr_t) bytes & (sizeof(memory_word_t) - 1)) != 0) {
        *bytes++ = byte;
        count--;
    }

    /* Replicate the fill byte across each aligned 64-bit store. */
    memory_word_t word = (memory_word_t) byte * UINT64_C(0x0101010101010101);
    while (count >= sizeof(memory_word_t)) {
        *(memory_word_t *) bytes = word;
        bytes += sizeof(memory_word_t);
        count -= sizeof(memory_word_t);
    }

    /* Finish the trailing bytes without writing beyond the requested range. */
    while (count > 0) {
        *bytes++ = byte;
        count--;
    }
    return dest;
}

uint32_t get32(uintptr_t addr)
{
    return *(volatile uint32_t *) addr;
}

void put32(uintptr_t addr, uint32_t value)
{
    *(volatile uint32_t *) addr = value;
}

void wait_cycles(uint64_t cycles)
{
    for (uint64_t i = 0; i < cycles; i++) {
        asm volatile("nop");
    }
}
