#include "allocator.h"

#include <limits.h>

#include "buddy.h"
#include "list.h"
#include "util.h"

/***** Private constants *****/

#define KERNEL_ALLOC_ALIGNMENT 8
#define POOL_BITMAP_BYTES (PAGE_SIZE / KERNEL_ALLOC_ALIGNMENT / CHAR_BIT)
#define POOL_COUNT (sizeof(pool_chunk_sizes) / sizeof(pool_chunk_sizes[0]))

/***** Private types *****/

enum {
    KERNEL_BLOCK_SMALL,
    KERNEL_BLOCK_LARGE,
};

typedef struct {
    uint64_t kind;
} kernel_block_t;

typedef struct free_chunk {
    struct free_chunk *next;
} free_chunk_t;

typedef struct {
    kernel_block_t block;
    list_head_t available;
    free_chunk_t *first_free;
    size_t pool_index;
    size_t chunk_count;
    size_t free_count;
    uint8_t allocated[POOL_BITMAP_BYTES];
} pool_page_t;

_Static_assert(sizeof(free_chunk_t) <= KERNEL_ALLOC_ALIGNMENT, "Free chunk must fit a link");
_Static_assert(sizeof(pool_page_t) % KERNEL_ALLOC_ALIGNMENT == 0, "Pool payload alignment");
_Static_assert(sizeof(kernel_block_t) % KERNEL_ALLOC_ALIGNMENT == 0, "Large payload alignment");
_Static_assert(sizeof(pool_page_t) + 1536 <= PAGE_SIZE, "A pool page must hold its largest chunk");

/***** Private data *****/

extern char SIMPLE_HEAP_BEGIN[];
extern char SIMPLE_HEAP_END[];

static uintptr_t heap_current;

static const size_t pool_chunk_sizes[] = {
    8, 16, 32, 48, 64, 96, 128, 192, 256, 384, 512, 768, 1024, 1536,
};
static list_head_t pool_pages[POOL_COUNT];
static uint8_t *owned_pages;

/***** Private function declarations *****/

/** Check the ownership or allocation bit for the given index. */
static bool bitmap_test(const uint8_t *bitmap, size_t index);

/** Update the bit at index while preserving other entries in the same byte. */
static void bitmap_set(uint8_t *bitmap, size_t index, bool allocated);

/** Convert an in-range kernel VA to a frame index relative to the managed RAM start. */
static size_t allocation_page_index(const void *address);

/** Allocate a buddy block and record ownership of its first page. */
static void *allocate_backing(size_t order);

/** Return a backing block to buddy and clear ownership on success. */
static bool release_backing(void *address);

/** Split a new backing page into chunks and put it on its size class's available list. */
static pool_page_t *create_pool_page(size_t pool_index);

/** Take one chunk from the given size class, adding a page when the class is empty. */
static void *allocate_small(size_t pool_index);

/** Use the smallest buddy block that fits both the payload and its header. */
static void *allocate_large(size_t size);

/** Validate and free a live chunk, returning its page to buddy when it becomes empty. */
static bool free_small(pool_page_t *page, void *address);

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

bool kernel_allocator_init(void)
{
    if (owned_pages != NULL || !buddy_is_ready()) {
        return false;
    }

    size_t page_count = (buddy_end_pa() - buddy_begin_pa()) >> PAGE_SHIFT;
    size_t bitmap_size = align_up(page_count, CHAR_BIT) / CHAR_BIT;
    uint8_t *pages = simple_malloc(bitmap_size);

    if (pages == NULL) {
        return false;
    }
    memset(pages, 0, bitmap_size);
    for (size_t pool_index = 0; pool_index < POOL_COUNT; pool_index++) {
        LIST_INIT(&pool_pages[pool_index]);
    }
    owned_pages = pages;
    return true;
}

void *kernel_malloc(size_t size)
{
    if (owned_pages == NULL || size == 0) {
        return NULL;
    }
    for (size_t pool_index = 0; pool_index < POOL_COUNT; pool_index++) {
        if (size <= pool_chunk_sizes[pool_index]) {
            return allocate_small(pool_index);
        }
    }
    return allocate_large(size);
}

bool kernel_free(void *address)
{
    if (address == NULL) {
        return true;
    }
    if (!kernel_allocator_owns_head_page(address)) {
        return false;
    }

    kernel_block_t *block = (kernel_block_t *) align_down((uintptr_t) address, PAGE_SIZE);

    if (block->kind == KERNEL_BLOCK_SMALL) {
        return free_small((pool_page_t *) block, address);
    }
    return block->kind == KERNEL_BLOCK_LARGE && address == (void *) (block + 1) &&
           release_backing(block);
}

bool kernel_allocator_owns_head_page(const void *address)
{
    uintptr_t page_va = (uintptr_t) address;

    return owned_pages != NULL && page_va >= kernel_phys_to_virt(buddy_begin_pa()) &&
           page_va < kernel_phys_to_virt(buddy_end_pa()) &&
           bitmap_test(owned_pages, allocation_page_index(address));
}

static bool bitmap_test(const uint8_t *bitmap, size_t index)
{
    return (bitmap[index / CHAR_BIT] & (1U << (index % CHAR_BIT))) != 0;
}

static void bitmap_set(uint8_t *bitmap, size_t index, bool allocated)
{
    uint8_t mask = 1U << (index % CHAR_BIT);

    if (allocated) {
        bitmap[index / CHAR_BIT] |= mask;
    } else {
        bitmap[index / CHAR_BIT] &= (uint8_t) ~mask;
    }
}

static size_t allocation_page_index(const void *address)
{
    return (kernel_virt_to_phys((uintptr_t) address) - buddy_begin_pa()) >> PAGE_SHIFT;
}

static void *allocate_backing(size_t order)
{
    void *address = buddy_alloc_order(order);

    if (address != NULL) {
        bitmap_set(owned_pages, allocation_page_index(address), true);
    }
    return address;
}

static bool release_backing(void *address)
{
    if (!buddy_free_pages(address)) {
        return false;
    }
    bitmap_set(owned_pages, allocation_page_index(address), false);
    return true;
}

static pool_page_t *create_pool_page(size_t pool_index)
{
    pool_page_t *page = allocate_backing(0);

    if (page == NULL) {
        return NULL;
    }

    size_t chunk_size = pool_chunk_sizes[pool_index];
    uint8_t *chunks = (uint8_t *) (page + 1);

    page->block.kind = KERNEL_BLOCK_SMALL;
    page->pool_index = pool_index;
    page->chunk_count = (PAGE_SIZE - sizeof(*page)) / chunk_size;
    page->free_count = page->chunk_count;
    page->first_free = NULL;
    memset(page->allocated, 0, sizeof(page->allocated));

    for (size_t index = page->chunk_count; index > 0; index--) {
        free_chunk_t *chunk = (free_chunk_t *) (chunks + (index - 1) * chunk_size);

        chunk->next = page->first_free;
        page->first_free = chunk;
    }
    list_add_first(&page->available, &pool_pages[pool_index]);
    return page;
}

static void *allocate_small(size_t pool_index)
{
    list_head_t *available = &pool_pages[pool_index];
    pool_page_t *page;

    if (list_is_empty(available)) {
        page = create_pool_page(pool_index);
        if (page == NULL) {
            return NULL;
        }
    } else {
        page = container_of(available->next, pool_page_t, available);
    }

    free_chunk_t *chunk = page->first_free;
    size_t index = ((uintptr_t) chunk - (uintptr_t) (page + 1)) / pool_chunk_sizes[pool_index];

    bitmap_set(page->allocated, index, true);
    page->first_free = chunk->next;
    chunk->next = NULL;
    page->free_count--;
    if (page->free_count == 0) {
        list_remove(&page->available);
    }
    return chunk;
}

static void *allocate_large(size_t size)
{
    const size_t max_bytes = (size_t) PAGE_SIZE << CONFIG_BUDDY_MAX_ORDER;

    if (size > max_bytes - sizeof(kernel_block_t)) {
        return NULL;
    }

    size_t required_bytes = size + sizeof(kernel_block_t);
    size_t order = 0;

    while (((size_t) PAGE_SIZE << order) < required_bytes) {
        order++;
    }

    kernel_block_t *block = allocate_backing(order);

    if (block == NULL) {
        return NULL;
    }
    block->kind = KERNEL_BLOCK_LARGE;
    return block + 1;
}

static bool free_small(pool_page_t *page, void *address)
{
    uintptr_t start = (uintptr_t) (page + 1);
    uintptr_t target = (uintptr_t) address;
    size_t pool_index = page->pool_index;

    if (target < start || pool_index >= POOL_COUNT) {
        return false;
    }

    size_t chunk_size = pool_chunk_sizes[pool_index];
    size_t offset = target - start;
    size_t index = offset / chunk_size;

    if (offset % chunk_size != 0 || index >= page->chunk_count ||
        !bitmap_test(page->allocated, index)) {
        return false;
    }

    bitmap_set(page->allocated, index, false);
    free_chunk_t *chunk = address;
    chunk->next = page->first_free;
    page->first_free = chunk;
    if (page->free_count++ == 0) {
        list_add_first(&page->available, &pool_pages[pool_index]);
    }
    if (page->free_count == page->chunk_count) {
        list_remove(&page->available);
        if (!release_backing(page)) {
            list_add_first(&page->available, &pool_pages[pool_index]);
        }
    }
    return true;
}
