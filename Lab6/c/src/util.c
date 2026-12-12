#include "util.h"

/***** Private constants *****/

/***** Private types *****/

/* Word stores must be allowed to alias any destination object. */
typedef uint64_t memset_word_t __attribute__((__may_alias__));

/***** Private data *****/

/***** Private function declarations *****/

/***** Function implementations *****/

void *memset(void *dest, int value, size_t count)
{
    unsigned char *bytes = dest;
    unsigned char byte = (unsigned char) value;

    /* Reach an 8-byte boundary before using word stores. */
    while (count > 0 && ((uintptr_t) bytes & (sizeof(memset_word_t) - 1)) != 0) {
        *bytes++ = byte;
        count--;
    }

    /* Replicate the fill byte across each aligned 64-bit store. */
    memset_word_t word = (memset_word_t) byte * UINT64_C(0x0101010101010101);
    while (count >= sizeof(memset_word_t)) {
        *(memset_word_t *) bytes = word;
        bytes += sizeof(memset_word_t);
        count -= sizeof(memset_word_t);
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
