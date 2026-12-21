#include "buddy.h"

#include "allocator.h"
#include "list.h"
#include "util.h"

/***** Private constants *****/

#define BUDDY_ORDER_COUNT (CONFIG_BUDDY_MAX_ORDER + 1)

/***** Private types *****/

typedef enum {
    BUDDY_PAGE_RESERVED,
    BUDDY_PAGE_FREE,
    BUDDY_PAGE_ALLOCATED,
    BUDDY_PAGE_TAIL,
} buddy_page_state_t;

typedef struct {
    uint8_t state : 2;
    uint8_t order : 6;
} buddy_page_t;

typedef struct {
    list_head_t head;
    size_t count;
} buddy_free_area_t;

_Static_assert(sizeof(buddy_page_t) == 1, "Buddy metadata must occupy one byte per frame");
_Static_assert(CONFIG_BUDDY_MAX_ORDER >= 6 && CONFIG_BUDDY_MAX_ORDER < 32 - PAGE_SHIFT,
               "Invalid maximum buddy order");

/***** Private data *****/

static buddy_page_t *buddy_pages;
static uintptr_t buddy_ram_begin;
static size_t buddy_page_count;
static buddy_free_area_t buddy_free_areas[BUDDY_ORDER_COUNT];
static bool buddy_ready;

/***** Private function declarations *****/

/** Read a root cell count of one or two, keeping the caller's default if absent. */
static fdt_error_t read_cell_count(const fdt_t *fdt, const char *name, uint32_t *count);

/** Decode one or two big-endian DTB cells as an unsigned value. */
static uint64_t read_cells(const uint8_t *value, uint32_t count);

/** Test whether a frame heads a free block of the given order. */
static bool is_free_block(size_t page_index, size_t order);

/** Mark all frames intersecting the physical reservation before building free lists. */
static void mark_reserved(physical_range_t range);

/** Merge adjacent free buddy pairs and link the resulting blocks by order. */
static void build_free_lists(void);

/** Return the kernel VA of the free-list link stored at the start of a frame. */
static list_head_t *page_link(size_t page_index);

/** Mark the block's head free and add it to the list for its order. */
static void add_free_block(size_t page_index, size_t order);

/** Unlink a free block and decrement its order's count, leaving metadata to the caller. */
static void remove_free_block(size_t page_index, size_t order);

/***** Function implementations *****/

fdt_error_t buddy_read_range_from_fdt(const fdt_t *fdt, uintptr_t *begin, uintptr_t *end)
{
    uint32_t address_cells = 2;
    uint32_t size_cells = 1;
    const uint8_t *value;
    size_t size;

    if (fdt == NULL || begin == NULL || end == NULL) {
        return FDT_ERROR_INVALID_ARGUMENT;
    }

    fdt_error_t error = read_cell_count(fdt, "#address-cells", &address_cells);

    if (error != FDT_SUCCESS) {
        return error;
    }
    error = read_cell_count(fdt, "#size-cells", &size_cells);
    if (error != FDT_SUCCESS) {
        return error;
    }

    error = fdt_get_property(fdt, "/memory@0", "reg", &value, &size);
    if (error == FDT_ERROR_NOT_FOUND) {
        error = fdt_get_property(fdt, "/memory", "reg", &value, &size);
    }
    if (error != FDT_SUCCESS) {
        return error;
    }

    size_t address_bytes = address_cells * sizeof(uint32_t);
    size_t tuple_size = address_bytes + size_cells * sizeof(uint32_t);

    if (size < tuple_size || size % tuple_size != 0) {
        return FDT_ERROR_INVALID_STRUCTURE;
    }

    uint64_t address = read_cells(value, address_cells);
    uint64_t length = read_cells(value + address_bytes, size_cells);

    if (address > UINTPTR_MAX || length == 0 || length > UINTPTR_MAX - address) {
        return FDT_ERROR_INVALID_STRUCTURE;
    }

    *begin = (uintptr_t) address;
    *end = (uintptr_t) (address + length);
    return FDT_SUCCESS;
}

static fdt_error_t read_cell_count(const fdt_t *fdt, const char *name, uint32_t *count)
{
    const uint8_t *value;
    size_t size;
    fdt_error_t error = fdt_get_property(fdt, "/", name, &value, &size);

    if (error == FDT_ERROR_NOT_FOUND) {
        return FDT_SUCCESS;
    }
    if (error != FDT_SUCCESS) {
        return error;
    }
    if (size != sizeof(uint32_t)) {
        return FDT_ERROR_INVALID_STRUCTURE;
    }

    *count = read_be32(value);
    return *count >= 1 && *count <= 2 ? FDT_SUCCESS : FDT_ERROR_INVALID_STRUCTURE;
}

static uint64_t read_cells(const uint8_t *value, uint32_t count)
{
    uint64_t result = read_be32(value);

    if (count == 2) {
        result = (result << 32) | read_be32(value + sizeof(uint32_t));
    }
    return result;
}

bool buddy_init(physical_range_t ram, const physical_range_t *reserved, size_t reserved_count)
{
    if (buddy_ready || ram.begin >= ram.end || ram.begin >= PA_DEVICE_BASE ||
        (reserved == NULL && reserved_count != 0)) {
        return false;
    }

    if (ram.end > PA_DEVICE_BASE) {
        ram.end = PA_DEVICE_BASE;
    }
    ram.begin = align_up(ram.begin, PAGE_SIZE);
    ram.end = align_down(ram.end, PAGE_SIZE);

    physical_range_t heap = {
        .begin = kernel_virt_to_phys(simple_allocator_begin()),
        .end = kernel_virt_to_phys(simple_allocator_end()),
    };
    if (ram.begin >= ram.end || heap.begin < ram.begin || heap.end > ram.end) {
        return false;
    }

    for (size_t index = 0; index < reserved_count; index++) {
        if (reserved[index].begin >= reserved[index].end) {
            return false;
        }
    }

    size_t first_page = ram.begin >> PAGE_SHIFT;
    size_t page_count = ram.end >> PAGE_SHIFT;
    buddy_page_t *pages = simple_malloc(page_count * sizeof(*pages));

    if (pages == NULL) {
        return false;
    }
    for (size_t page_index = 0; page_index < page_count; page_index++) {
        buddy_page_state_t state = page_index < first_page ? BUDDY_PAGE_RESERVED : BUDDY_PAGE_FREE;

        pages[page_index] = (buddy_page_t) { state, 0 };
    }
    for (size_t order = 0; order < BUDDY_ORDER_COUNT; order++) {
        LIST_INIT(&buddy_free_areas[order].head);
    }

    buddy_pages = pages;
    buddy_ram_begin = ram.begin;
    buddy_page_count = page_count;
    for (size_t index = 0; index < reserved_count; index++) {
        mark_reserved(reserved[index]);
    }
    build_free_lists();
    buddy_ready = true;
    return true;
}

static void mark_reserved(physical_range_t range)
{
    if (range.begin >= buddy_end_pa()) {
        return;
    }
    if (range.end > buddy_end_pa()) {
        range.end = buddy_end_pa();
    }

    size_t last_page = (range.end - 1) >> PAGE_SHIFT;

    for (size_t page_index = range.begin >> PAGE_SHIFT; page_index <= last_page; page_index++) {
        buddy_pages[page_index] = (buddy_page_t) { BUDDY_PAGE_RESERVED, 0 };
    }
}

static void build_free_lists(void)
{
    for (size_t order = 0; order < CONFIG_BUDDY_MAX_ORDER; order++) {
        size_t block_pages = 1UL << order;

        for (size_t page_index = 0; page_index + block_pages < buddy_page_count;
             page_index += block_pages * 2) {
            size_t buddy_index = page_index + block_pages;

            if (is_free_block(page_index, order) && is_free_block(buddy_index, order)) {
                buddy_pages[page_index].order++;
                buddy_pages[buddy_index].state = BUDDY_PAGE_TAIL;
            }
        }
    }
    for (size_t page_index = buddy_ram_begin >> PAGE_SHIFT; page_index < buddy_page_count;) {
        if (buddy_pages[page_index].state != BUDDY_PAGE_FREE) {
            page_index++;
            continue;
        }

        size_t order = buddy_pages[page_index].order;

        add_free_block(page_index, order);
        page_index += 1UL << order;
    }
}

bool buddy_is_ready(void)
{
    return buddy_ready;
}

uintptr_t buddy_begin_pa(void)
{
    return buddy_ram_begin;
}

uintptr_t buddy_end_pa(void)
{
    return buddy_page_count << PAGE_SHIFT;
}

void *buddy_alloc_order(size_t order)
{
    if (!buddy_ready || order > CONFIG_BUDDY_MAX_ORDER) {
        return NULL;
    }

    size_t free_order = order;

    while (free_order < BUDDY_ORDER_COUNT && buddy_free_areas[free_order].count == 0) {
        free_order++;
    }
    if (free_order == BUDDY_ORDER_COUNT) {
        return NULL;
    }

    list_head_t *link = buddy_free_areas[free_order].head.next;
    size_t page_index = kernel_virt_to_phys((uintptr_t) link) >> PAGE_SHIFT;

    remove_free_block(page_index, free_order);
    while (free_order > order) {
        free_order--;
        add_free_block(page_index + (1UL << free_order), free_order);
    }
    buddy_pages[page_index] = (buddy_page_t) { BUDDY_PAGE_ALLOCATED, order };
    return link;
}

bool buddy_free_pages(void *base_va)
{
    uintptr_t block_va = (uintptr_t) base_va;

    if (!buddy_ready || block_va < KERNEL_LINEAR_BASE ||
        block_va >= kernel_phys_to_virt(buddy_end_pa()) ||
        block_va % PAGE_SIZE != 0) {
        return false;
    }

    size_t page_index = kernel_virt_to_phys(block_va) >> PAGE_SHIFT;

    if (buddy_pages[page_index].state != BUDDY_PAGE_ALLOCATED) {
        return false;
    }

    size_t order = buddy_pages[page_index].order;

    while (order < CONFIG_BUDDY_MAX_ORDER) {
        size_t buddy_index = page_index ^ (1UL << order);

        if (buddy_index >= buddy_page_count || !is_free_block(buddy_index, order)) {
            break;
        }
        remove_free_block(buddy_index, order);
        if (buddy_index < page_index) {
            buddy_pages[page_index].state = BUDDY_PAGE_TAIL;
            page_index = buddy_index;
        } else {
            buddy_pages[buddy_index].state = BUDDY_PAGE_TAIL;
        }
        order++;
    }

    add_free_block(page_index, order);
    return true;
}

size_t buddy_free_block_count(size_t order)
{
    if (!buddy_ready || order > CONFIG_BUDDY_MAX_ORDER) {
        return 0;
    }

    return buddy_free_areas[order].count;
}

static bool is_free_block(size_t page_index, size_t order)
{
    return buddy_pages[page_index].state == BUDDY_PAGE_FREE &&
           buddy_pages[page_index].order == order;
}

static list_head_t *page_link(size_t page_index)
{
    return (list_head_t *) kernel_phys_to_virt(page_index << PAGE_SHIFT);
}

static void add_free_block(size_t page_index, size_t order)
{
    buddy_free_area_t *area = &buddy_free_areas[order];

    list_add_first(page_link(page_index), &area->head);
    area->count++;
    buddy_pages[page_index] = (buddy_page_t) { BUDDY_PAGE_FREE, order };
}

static void remove_free_block(size_t page_index, size_t order)
{
    list_remove(page_link(page_index));
    buddy_free_areas[order].count--;
}
