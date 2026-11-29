#include "util.h"

/***** Private constants *****/

/***** Private types *****/

/***** Private data *****/

/***** Private function declarations *****/

/***** Function implementations *****/

void *memset(void *dest, int value, size_t count)
{
    unsigned char *bytes = dest;
    for (size_t i = 0; i < count; i++) {
        bytes[i] = (unsigned char) value;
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
