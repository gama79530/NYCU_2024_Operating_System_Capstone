#include "allocator.h"

#include "util.h"

/***** Private constants *****/

/***** Private types *****/

/***** Private data *****/

extern char SIMPLE_HEAP_BEGIN[];
extern char SIMPLE_HEAP_END[];

static uintptr_t heap_current;

/***** Private function declarations *****/

/***** Function implementations *****/

void simple_allocator_init(void)
{
    heap_current = simple_allocator_begin();
}

void *simple_malloc(size_t size)
{
    if (size == 0 || size > simple_allocator_remaining()) {
        return NULL;
    }

    uintptr_t allocated = heap_current;

    /* The heap end is aligned, so rounding up cannot extend past it. */
    heap_current = align_up(allocated + size, CONFIG_SIMPLE_ALLOCATOR_ALIGNMENT);
    return (void *) allocated;
}

uintptr_t simple_allocator_begin(void)
{
    return (uintptr_t) SIMPLE_HEAP_BEGIN;
}

uintptr_t simple_allocator_current(void)
{
    return heap_current;
}

uintptr_t simple_allocator_end(void)
{
    return (uintptr_t) SIMPLE_HEAP_END;
}

size_t simple_allocator_remaining(void)
{
    if (heap_current == 0) {
        return 0;
    }

    return simple_allocator_end() - heap_current;
}
