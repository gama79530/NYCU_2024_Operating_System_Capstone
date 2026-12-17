#include "fdt.h"

#include "config.h"
#include "error.h"
#include "string.h"
#include "util.h"

/***** Private constants *****/

#define FDT_MAGIC 0xD00DFEEDU
#define FDT_ERROR_COUNT (sizeof(fdt_error_messages) / sizeof(fdt_error_messages[0]))

#define FDT_SUPPORTED_VERSION 17
#define FDT_ALIGNMENT 4

#define FDT_BEGIN_NODE 0x00000001U
#define FDT_END_NODE 0x00000002U
#define FDT_PROP 0x00000003U
#define FDT_NOP 0x00000004U
#define FDT_END 0x00000009U

#define FDT_TRAVERSE_STOP ((fdt_error_t) 1)

/***** Private types *****/

/*
 * Devicetree .dtb Structure:
 * https://devicetree-specification.readthedocs.io/en/stable/flattened-format.html
 * +-----------------------------------------------------------+
 * |   alignment - 8 bytes,        fdt_header_t                |
 * +-----------------------------------------------------------+
 * |                       (free space)                        |
 * +-----------------------------------------------------------+
 * |   alignment - 8 bytes,        memory reservation block    |
 * +-----------------------------------------------------------+
 * |                       (free space)                        |
 * +-----------------------------------------------------------+
 * |   alignment - 4 bytes,        structure block             |
 * +-----------------------------------------------------------+
 * |                       (free space)                        |
 * +-----------------------------------------------------------+
 * |   no alignment requirement,   strings block               |
 * +-----------------------------------------------------------+
 * |                       (free space)                        |
 * +-----------------------------------------------------------+
 */

/* All header fields are 32-bit big-endian integers. */
typedef struct fdt_header {
    uint32_t magic;             // 0xD00DFEED
    uint32_t totalsize;         // size in bytes of the devicetree data structure
    uint32_t off_dt_struct;     // offset of the structure block
    uint32_t off_dt_strings;    // offset of the string block
    uint32_t off_mem_rsvmap;    // offset of the memory reservation block
    uint32_t version;
    uint32_t last_comp_version;
    uint32_t boot_cpuid_phys;
    uint32_t size_dt_strings;   // length of the strings block
    uint32_t size_dt_struct;    // length of the structure block
} fdt_header_t;

/*
 * memory reservation block:
 * 1. consists of a list of pairs of 64-bit big-endian integers
 * 2. terminated with an entry where both address and size are equal to 0.
 * 3. physical address and size in bytes of a reserved memory region
 */
typedef struct fdt_reserve_entry {
    uint64_t address;
    uint64_t size;
} fdt_reserve_entry_t;

/*
 * structure block:
 * 1. Tokens start on a 4-byte boundary and payloads are padded as needed.
 * 2. FDT_END token marks the end of the structure block.
 *
 * tree node:
 *
 * +-------------------------------------------+
 * |   (optional) FDT_NOP, any number          |
 * +-------------------------------------------+
 * |   FDT_BEGIN_NODE                          |
 * +-------------------------------------------+
 * |   node name, null-terminated name string  |
 * +-------------------------------------------+
 * |   properties of the node                  |
 * +-------------------------------------------+
 * |   child nodes                             |
 * +-------------------------------------------+
 * |   (optional) FDT_NOP, any number          |
 * +-------------------------------------------+
 * |   FDT_END_NODE                            |
 * +-------------------------------------------+
 */

/*
 * property of node:
 *
 * +-------------------------------------------+
 * |   (optional) FDT_NOP, any number          |
 * +-------------------------------------------+
 * |   FDT_PROP                                |
 * +-------------------------------------------+
 * |   fdt_property_t                          |
 * +-------------------------------------------+
 * |   property’s value                        |
 * +-------------------------------------------+
 */

/* Both fields are 32-bit big-endian integers. */
typedef struct fdt_property {
    uint32_t len;               // length of the property’s value in bytes
    uint32_t nameoff;           // offset into the strings block for property’s name
} fdt_property_t;

/* strings block: Store concatenated null-terminated property name strings. */

_Static_assert(sizeof(fdt_header_t) == 40, "FDT header must be 40 bytes");
_Static_assert(sizeof(fdt_reserve_entry_t) == 16, "FDT reservation entry must be 16 bytes");
_Static_assert(sizeof(fdt_property_t) == 8, "FDT property header must be 8 bytes");

typedef struct {
    const char *path;
    const char *name;
    const uint8_t *value;
    size_t size;
    bool found;
    bool path_matches[CONFIG_FDT_MAX_DEPTH];
} fdt_property_lookup_t;

typedef struct {
    uint32_t address_cells;
    uint32_t size_cells;
    int memory_depth;
    uintptr_t begin;
    uintptr_t end;
    bool found;
} fdt_memory_lookup_t;

typedef enum {
    FDT_TRAVERSE_BEGIN_NODE,
    FDT_TRAVERSE_END_NODE,
    FDT_TRAVERSE_PROPERTY,
} fdt_traverse_item_type_t;

typedef struct {
    fdt_traverse_item_type_t type;
    int depth;
    const char *node_name;
    const char *property_name;
    const uint8_t *property_value;
    size_t property_size;
} fdt_traverse_item_t;

typedef fdt_error_t (*fdt_callback_t)(const fdt_traverse_item_t *item, void *context);

/***** Private data *****/

static const char *const fdt_error_messages[] = {
    "Invalid argument.",      "Invalid FDT magic.",      "FDT data is out of range.",
    "Invalid FDT structure.", "FDT property not found.",
};



/***** Private function declarations *****/

/* Read one big-endian 32-bit word from the structure block and advance cursor. */
static bool fdt_read_u32(const uint8_t **cursor, const uint8_t *limit, uint32_t *value);

/* Skip a null-terminated node name and align cursor to the next FDT token. */
static bool fdt_skip_node_name(const uint8_t **cursor, const uint8_t *limit);

/* Skip size bytes and align cursor to the next FDT token boundary. */
static bool fdt_skip_bytes_aligned(const uint8_t **cursor, const uint8_t *limit, size_t size);

/*
 * Walk the FDT structure block and call callback for each node/property item.
 *
 * The traversal keeps only a depth stack; callbacks decide whether to collect
 * data, ignore items, or stop early with FDT_TRAVERSE_STOP.
 */
static fdt_error_t fdt_traverse(const fdt_t *fdt, fdt_callback_t callback, void *context);

/* Parse one FDT_PROP token payload and pass it to the traversal callback. */
static fdt_error_t fdt_parse_property(const fdt_t *fdt,
                                      const uint8_t **cursor,
                                      const uint8_t *limit,
                                      int depth,
                                      const char *node_name,
                                      fdt_callback_t callback,
                                      void *callback_context);

/*
 * Traversal callback used by fdt_get_property().
 *
 * It tracks which depth levels match the requested path and stops traversal
 * once the target property is found.
 */
static fdt_error_t fdt_property_lookup_callback(const fdt_traverse_item_t *item, void *context);

/* Locate a root-level memory node and decode its first reg tuple. */
static fdt_error_t fdt_memory_lookup_callback(const fdt_traverse_item_t *item, void *context);

/* Decode an unsigned integer encoded in one or two cells. */
static bool fdt_read_cells(const uint8_t *value, uint32_t cells, uint64_t *result);

/* Return true for the standard memory or memory@unit-address node names. */
static bool fdt_is_memory_node(const char *node_name);

/* Return true when node_name matches the requested path component at depth. */
static bool fdt_path_component_matches(const char *path, int depth, const char *node_name);

/* Return true when the requested path ends exactly at depth. */
static bool fdt_path_ends_at_depth(const char *path, int depth);

/* Return a validated string-block pointer for a property name offset. */
static const char *fdt_string_at(const fdt_t *fdt, uint32_t offset);

/***** Function implementations *****/

const char *fdt_error_string(fdt_error_t error)
{
    if (error >= FDT_SUCCESS) {
        return "Unknown FDT error.";
    }

    size_t index = error_code_to_index(error);

    if (index >= FDT_ERROR_COUNT) {
        return "Unknown FDT error.";
    }

    return fdt_error_messages[index];
}

fdt_error_t fdt_init(fdt_t *fdt, const void *blob, size_t available_bytes)
{
    const uint8_t *base = blob;
    uint32_t total_size;
    uint32_t struct_offset;
    uint32_t strings_offset;
    uint32_t struct_size;
    uint32_t strings_size;

    if (fdt == NULL || blob == NULL) {
        return FDT_ERROR_INVALID_ARGUMENT;
    }
    if (available_bytes < sizeof(fdt_header_t) || available_bytes > UINTPTR_MAX - (uintptr_t) base) {
        return FDT_ERROR_OUT_OF_RANGE;
    }

    /* Use the on-disk layout to locate each field in the byte buffer. */
    if (read_be32(base + offsetof(fdt_header_t, magic)) != FDT_MAGIC) {
        return FDT_ERROR_INVALID_MAGIC;
    }

    total_size = read_be32(base + offsetof(fdt_header_t, totalsize));
    struct_offset = read_be32(base + offsetof(fdt_header_t, off_dt_struct));
    strings_offset = read_be32(base + offsetof(fdt_header_t, off_dt_strings));
    struct_size = read_be32(base + offsetof(fdt_header_t, size_dt_struct));
    strings_size = read_be32(base + offsetof(fdt_header_t, size_dt_strings));

    if (total_size < sizeof(fdt_header_t) || total_size > available_bytes ||
        struct_offset > total_size || strings_offset > total_size ||
        struct_size > total_size - struct_offset || strings_size > total_size - strings_offset) {
        return FDT_ERROR_OUT_OF_RANGE;
    }

    if (read_be32(base + offsetof(fdt_header_t, version)) < FDT_SUPPORTED_VERSION ||
        read_be32(base + offsetof(fdt_header_t, last_comp_version)) > FDT_SUPPORTED_VERSION ||
        struct_offset < sizeof(fdt_header_t) || strings_offset < sizeof(fdt_header_t) ||
        (struct_offset & (FDT_ALIGNMENT - 1)) != 0) {
        return FDT_ERROR_INVALID_STRUCTURE;
    }

    fdt->base = base;
    fdt->total_size = total_size;
    fdt->struct_begin = base + struct_offset;
    fdt->struct_end = fdt->struct_begin + struct_size;
    fdt->strings_begin = (const char *) base + strings_offset;
    fdt->strings_end = fdt->strings_begin + strings_size;

    return FDT_SUCCESS;
}

static fdt_error_t fdt_traverse(const fdt_t *fdt, fdt_callback_t callback, void *context)
{
    const uint8_t *cursor;
    const char *node_stack[CONFIG_FDT_MAX_DEPTH];
    int depth = -1;
    bool root_seen = false;

    if (fdt == NULL || callback == NULL) {
        return FDT_ERROR_INVALID_ARGUMENT;
    }

    if (fdt->struct_begin == NULL || fdt->struct_end == NULL) {
        return FDT_ERROR_INVALID_ARGUMENT;
    }

    cursor = fdt->struct_begin;
    while (cursor < fdt->struct_end) {
        uint32_t token;

        if (!fdt_read_u32(&cursor, fdt->struct_end, &token)) {
            return FDT_ERROR_INVALID_STRUCTURE;
        }

        switch (token) {
        case FDT_BEGIN_NODE: {
            fdt_traverse_item_t item;
            fdt_error_t error;
            const char *node_name;

            node_name = (const char *) cursor;
            if (depth == -1) {
                if (root_seen || cursor >= fdt->struct_end || *cursor != '\0') {
                    return FDT_ERROR_INVALID_STRUCTURE;
                }
                root_seen = true;
            }
            depth++;
            if (depth >= CONFIG_FDT_MAX_DEPTH) {
                return FDT_ERROR_INVALID_STRUCTURE;
            }

            node_stack[depth] = node_name;
            if (!fdt_skip_node_name(&cursor, fdt->struct_end)) {
                return FDT_ERROR_INVALID_STRUCTURE;
            }

            item.type = FDT_TRAVERSE_BEGIN_NODE;
            item.depth = depth;
            item.node_name = node_name;
            item.property_name = NULL;
            item.property_value = NULL;
            item.property_size = 0;
            error = callback(&item, context);
            if (error != FDT_SUCCESS) {
                return error;
            }
            break;
        }
        case FDT_END_NODE: {
            fdt_traverse_item_t item;
            fdt_error_t error;

            if (depth < 0) {
                return FDT_ERROR_INVALID_STRUCTURE;
            }

            item.type = FDT_TRAVERSE_END_NODE;
            item.depth = depth;
            item.node_name = node_stack[depth];
            item.property_name = NULL;
            item.property_value = NULL;
            item.property_size = 0;
            error = callback(&item, context);
            if (error != FDT_SUCCESS) {
                return error;
            }

            depth--;
            break;
        }
        case FDT_PROP: {
            if (depth < 0) {
                return FDT_ERROR_INVALID_STRUCTURE;
            }

            fdt_error_t error = fdt_parse_property(fdt, &cursor, fdt->struct_end, depth,
                                                   node_stack[depth], callback, context);
            if (error != FDT_SUCCESS) {
                return error;
            }
            break;
        }
        case FDT_NOP:
            break;
        case FDT_END:
            return root_seen && depth == -1 ? FDT_SUCCESS : FDT_ERROR_INVALID_STRUCTURE;
        default:
            return FDT_ERROR_INVALID_STRUCTURE;
        }
    }

    return FDT_ERROR_INVALID_STRUCTURE;
}

fdt_error_t fdt_get_property(const fdt_t *fdt,
                             const char *path,
                             const char *name,
                             const uint8_t **value,
                             size_t *size)
{
    fdt_error_t error;
    fdt_property_lookup_t lookup;

    if (fdt == NULL || path == NULL || name == NULL || value == NULL || size == NULL ||
        path[0] != '/') {
        return FDT_ERROR_INVALID_ARGUMENT;
    }

    lookup.path = path;
    lookup.name = name;
    lookup.value = NULL;
    lookup.size = 0;
    lookup.found = false;
    for (size_t i = 0; i < CONFIG_FDT_MAX_DEPTH; i++) {
        lookup.path_matches[i] = false;
    }

    error = fdt_traverse(fdt, fdt_property_lookup_callback, &lookup);
    if (error != FDT_SUCCESS && error != FDT_TRAVERSE_STOP) {
        return error;
    }

    if (!lookup.found) {
        return FDT_ERROR_NOT_FOUND;
    }

    *value = lookup.value;
    *size = lookup.size;
    return FDT_SUCCESS;
}

fdt_error_t fdt_get_memory_range(const fdt_t *fdt, uintptr_t *begin, uintptr_t *end)
{
    const uint8_t *value;
    size_t size;
    fdt_error_t error;
    fdt_memory_lookup_t lookup = {
        .address_cells = 2,
        .size_cells = 1,
        .memory_depth = -1,
        .begin = 0,
        .end = 0,
        .found = false,
    };

    if (fdt == NULL || begin == NULL || end == NULL) {
        return FDT_ERROR_INVALID_ARGUMENT;
    }

    error = fdt_get_property(fdt, "/", "#address-cells", &value, &size);
    if (error == FDT_SUCCESS) {
        if (size != sizeof(uint32_t)) {
            return FDT_ERROR_INVALID_STRUCTURE;
        }
        lookup.address_cells = read_be32(value);
    } else if (error != FDT_ERROR_NOT_FOUND) {
        return error;
    }

    error = fdt_get_property(fdt, "/", "#size-cells", &value, &size);
    if (error == FDT_SUCCESS) {
        if (size != sizeof(uint32_t)) {
            return FDT_ERROR_INVALID_STRUCTURE;
        }
        lookup.size_cells = read_be32(value);
    } else if (error != FDT_ERROR_NOT_FOUND) {
        return error;
    }

    if (lookup.address_cells == 0 || lookup.address_cells > 2 || lookup.size_cells == 0 ||
        lookup.size_cells > 2) {
        return FDT_ERROR_INVALID_STRUCTURE;
    }

    error = fdt_traverse(fdt, fdt_memory_lookup_callback, &lookup);
    if (error != FDT_SUCCESS && error != FDT_TRAVERSE_STOP) {
        return error;
    }
    if (!lookup.found) {
        return FDT_ERROR_NOT_FOUND;
    }

    *begin = lookup.begin;
    *end = lookup.end;
    return FDT_SUCCESS;
}

fdt_error_t fdt_get_initramfs_range(const fdt_t *fdt, uintptr_t *begin, uintptr_t *end)
{
    static const char *const names[] = {"linux,initrd-start", "linux,initrd-end"};
    uint64_t range[2];

    if (fdt == NULL || begin == NULL || end == NULL) {
        return FDT_ERROR_INVALID_ARGUMENT;
    }

    for (size_t i = 0; i < 2; i++) {
        const uint8_t *value;
        size_t size;
        fdt_error_t error = fdt_get_property(fdt, "/chosen", names[i], &value, &size);

        if (error != FDT_SUCCESS) {
            return error;
        }
        if ((size != 4 && size != 8) ||
            !fdt_read_cells(value, size / sizeof(uint32_t), &range[i])) {
            return FDT_ERROR_INVALID_STRUCTURE;
        }
    }

    if (range[0] >= range[1]) {
        return FDT_ERROR_INVALID_STRUCTURE;
    }

    *begin = (uintptr_t) range[0];
    *end = (uintptr_t) range[1];
    return FDT_SUCCESS;
}

static bool fdt_read_u32(const uint8_t **cursor, const uint8_t *limit, uint32_t *value)
{
    if (*cursor > limit || (size_t) (limit - *cursor) < sizeof(uint32_t)) {
        return false;
    }

    *value = read_be32(*cursor);
    *cursor += sizeof(uint32_t);
    return true;
}

static bool fdt_skip_node_name(const uint8_t **cursor, const uint8_t *limit)
{
    const uint8_t *end = *cursor;

    while (end < limit && *end != '\0') {
        end++;
    }

    if (end >= limit) {
        return false;
    }

    return fdt_skip_bytes_aligned(cursor, limit, (size_t) (end - *cursor) + 1);
}

static bool fdt_skip_bytes_aligned(const uint8_t **cursor, const uint8_t *limit, size_t size)
{
    /* Payloads start on a token boundary within the blob. */
    size_t padding = align_up(size, FDT_ALIGNMENT) - size;

    if (*cursor > limit) {
        return false;
    }
    size_t remaining = (size_t) (limit - *cursor);
    if (size > remaining || padding > remaining - size) {
        return false;
    }

    *cursor += size + padding;
    return true;
}

static fdt_error_t fdt_parse_property(const fdt_t *fdt,
                                      const uint8_t **cursor,
                                      const uint8_t *limit,
                                      int depth,
                                      const char *node_name,
                                      fdt_callback_t callback,
                                      void *callback_context)
{
    const uint8_t *property = *cursor;
    const char *name;
    fdt_traverse_item_t item;

    if (*cursor > limit || (size_t) (limit - *cursor) < sizeof(fdt_property_t)) {
        return FDT_ERROR_INVALID_STRUCTURE;
    }

    uint32_t length = read_be32(property + offsetof(fdt_property_t, len));
    *cursor += sizeof(fdt_property_t);

    const uint8_t *value = *cursor;
    if (!fdt_skip_bytes_aligned(cursor, limit, length)) {
        return FDT_ERROR_INVALID_STRUCTURE;
    }

    name = fdt_string_at(fdt, read_be32(property + offsetof(fdt_property_t, nameoff)));
    if (name == NULL) {
        return FDT_ERROR_OUT_OF_RANGE;
    }

    item.type = FDT_TRAVERSE_PROPERTY;
    item.depth = depth;
    item.node_name = node_name;
    item.property_name = name;
    item.property_value = value;
    item.property_size = length;

    return callback(&item, callback_context);
}

static fdt_error_t fdt_property_lookup_callback(const fdt_traverse_item_t *item, void *context)
{
    fdt_property_lookup_t *lookup = context;

    if (item->type == FDT_TRAVERSE_BEGIN_NODE) {
        if (item->depth == 0) {
            lookup->path_matches[0] = fdt_path_component_matches(lookup->path, 0, item->node_name);
        } else if (lookup->path_matches[item->depth - 1]) {
            lookup->path_matches[item->depth] =
                fdt_path_component_matches(lookup->path, item->depth, item->node_name);
        } else {
            lookup->path_matches[item->depth] = false;
        }
        return FDT_SUCCESS;
    }

    if (item->type == FDT_TRAVERSE_END_NODE) {
        lookup->path_matches[item->depth] = false;
        return FDT_SUCCESS;
    }

    if (item->type != FDT_TRAVERSE_PROPERTY || !lookup->path_matches[item->depth] ||
        !fdt_path_ends_at_depth(lookup->path, item->depth) ||
        strcmp(item->property_name, lookup->name) != 0) {
        return FDT_SUCCESS;
    }

    lookup->value = item->property_value;
    lookup->size = item->property_size;
    lookup->found = true;
    return FDT_TRAVERSE_STOP;
}

static fdt_error_t fdt_memory_lookup_callback(const fdt_traverse_item_t *item, void *context)
{
    fdt_memory_lookup_t *lookup = context;
    uint64_t address;
    uint64_t region_size;
    size_t address_bytes;
    size_t tuple_size;

    if (item->type == FDT_TRAVERSE_BEGIN_NODE) {
        if (item->depth == 1 && fdt_is_memory_node(item->node_name)) {
            lookup->memory_depth = item->depth;
        }
        return FDT_SUCCESS;
    }

    if (item->type == FDT_TRAVERSE_END_NODE) {
        if (item->depth == lookup->memory_depth) {
            lookup->memory_depth = -1;
        }
        return FDT_SUCCESS;
    }

    if (item->depth != lookup->memory_depth || strcmp(item->property_name, "reg") != 0) {
        return FDT_SUCCESS;
    }

    address_bytes = lookup->address_cells * sizeof(uint32_t);
    tuple_size = address_bytes + lookup->size_cells * sizeof(uint32_t);
    if (item->property_size < tuple_size || item->property_size % tuple_size != 0 ||
        !fdt_read_cells(item->property_value, lookup->address_cells, &address) ||
        !fdt_read_cells(item->property_value + address_bytes, lookup->size_cells, &region_size) ||
        region_size == 0 || region_size > (uintptr_t) -1 - address) {
        return FDT_ERROR_INVALID_STRUCTURE;
    }

    lookup->begin = (uintptr_t) address;
    lookup->end = (uintptr_t) (address + region_size);
    lookup->found = true;
    return FDT_TRAVERSE_STOP;
}

static bool fdt_read_cells(const uint8_t *value, uint32_t cells, uint64_t *result)
{
    if (value == NULL || result == NULL || cells == 0 || cells > 2) {
        return false;
    }

    *result = read_be32(value);
    if (cells == 2) {
        *result = (*result << 32) | read_be32(value + sizeof(uint32_t));
    }
    return true;
}

static bool fdt_is_memory_node(const char *node_name)
{
    static const char prefix[] = "memory";
    const size_t prefix_length = sizeof(prefix) - 1;

    return strncmp(node_name, prefix, prefix_length) == 0 &&
           (node_name[prefix_length] == '\0' || node_name[prefix_length] == '@');
}

static bool fdt_path_component_matches(const char *path, int depth, const char *node_name)
{
    const char *component;
    size_t component_length = 0;

    if (path == NULL || path[0] != '/' || node_name == NULL) {
        return false;
    }

    if (depth == 0) {
        return node_name[0] == '\0';
    }

    component = path + 1;
    for (int current_depth = 1; current_depth < depth; current_depth++) {
        while (*component != '\0' && *component != '/') {
            component++;
        }

        if (*component != '/') {
            return false;
        }

        component++;
    }

    if (*component == '\0' || *component == '/') {
        return false;
    }

    while (component[component_length] != '\0' && component[component_length] != '/') {
        component_length++;
    }

    return strlen(node_name) == component_length &&
           strncmp(node_name, component, component_length) == 0;
}

static bool fdt_path_ends_at_depth(const char *path, int depth)
{
    const char *component;

    if (path == NULL || path[0] != '/') {
        return false;
    }

    if (depth == 0) {
        return path[1] == '\0';
    }

    component = path + 1;
    for (int current_depth = 1; current_depth < depth; current_depth++) {
        while (*component != '\0' && *component != '/') {
            component++;
        }

        if (*component != '/') {
            return false;
        }

        component++;
    }

    while (*component != '\0' && *component != '/') {
        component++;
    }

    return *component == '\0';
}

static const char *fdt_string_at(const fdt_t *fdt, uint32_t offset)
{
    const char *string;

    if ((size_t) offset >= (size_t) (fdt->strings_end - fdt->strings_begin)) {
        return NULL;
    }

    string = fdt->strings_begin + offset;
    while (string < fdt->strings_end) {
        if (*string == '\0') {
            return fdt->strings_begin + offset;
        }
        string++;
    }

    return NULL;
}
