#include "initramfs.h"

#include "error.h"
#include "string.h"
#include "util.h"

/***** Private constants *****/

#define CPIO_NEWC_MAGIC "070701"
#define CPIO_NEWC_HEX_FIELD_SIZE 8
#define CPIO_NEWC_ALIGNMENT 4

#define INITRAMFS_ERROR_COUNT \
    (sizeof(initramfs_error_messages) / sizeof(initramfs_error_messages[0]))

/***** Private types *****/

/*
 * CPIO archive - new ascii format:
 * ref: https://man.freebsd.org/cgi/man.cgi?query=cpio&sektion=5
 *
 * +-------------------------------------------------------------------+
 * | file 1:   header          cpio_newc_header_t                      |
 * |           file name       char *                                  |
 * |           4-byte align    0 padding                               |
 * |           file content    char *                                  |
 * |           4-byte align    0 padding                               |
 * +-------------------------------------------------------------------+
 * | file 2:   header          cpio_newc_header_t                      |
 * |           file name       char *                                  |
 * |           4-byte align    0 padding                               |
 * |           file content    char *                                  |
 * |           4-byte align    0 padding                               |
 * +-------------------------------------------------------------------+
 * |                                                                   |
 * |                               .                                   |
 * |                               .                                   |
 * |                               .                                   |
 * |                                                                   |
 * +-------------------------------------------------------------------+
 * |                                                                   |
 * |  The file with name "TRAILER!!!" indicates the end of initramfs.  |
 * |                                                                   |
 * +-------------------------------------------------------------------+
 */

/* On-disk newc header. Each field after c_magic contains eight ASCII hex digits. */
typedef struct {
    char c_magic[6];  // "070701"
    char c_ino[8];
    char c_mode[8];
    char c_uid[8];
    char c_gid[8];
    char c_nlink[8];
    char c_mtime[8];
    char c_filesize[8];  // capital hex string
    char c_devmajor[8];
    char c_devminor[8];
    char c_rdevmajor[8];
    char c_rdevminor[8];
    char c_namesize[8];  // capital hex string
    char c_check[8];
} cpio_newc_header_t;

_Static_assert(sizeof(cpio_newc_header_t) == 110, "newc header must be 110 bytes");

/***** Private data *****/

static uintptr_t initramfs_range_begin;
static uintptr_t initramfs_range_end;

static const char *const initramfs_error_messages[] = {
    "Invalid argument.",
    "Invalid cpio magic.",
    "Invalid cpio format.",
    "Initramfs address or entry is out of range.",
    "No initramfs available.",
};

/***** Private function declarations *****/

/* Return true when [begin, begin + size) is inside the active archive range. */
static bool range_contains(uintptr_t begin, uintptr_t size);

/***** Function implementations *****/

fdt_error_t initramfs_read_range_from_fdt(const fdt_t *fdt, uintptr_t *begin, uintptr_t *end)
{
    static const char *const names[] = {"linux,initrd-start", "linux,initrd-end"};
    uint64_t range[2];

    if (fdt == NULL || begin == NULL || end == NULL) {
        return FDT_ERROR_INVALID_ARGUMENT;
    }

    for (size_t index = 0; index < sizeof(names) / sizeof(names[0]); index++) {
        const uint8_t *value;
        size_t size;
        fdt_error_t error = fdt_get_property(fdt, "/chosen", names[index], &value, &size);

        if (error != FDT_SUCCESS) {
            return error;
        }
        if (size == sizeof(uint32_t)) {
            range[index] = read_be32(value);
        } else if (size == sizeof(uint64_t)) {
            range[index] = ((uint64_t) read_be32(value) << 32) |
                           read_be32(value + sizeof(uint32_t));
        } else {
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

initramfs_error_t initramfs_set_range(const void *archive, size_t archive_size)
{
    uintptr_t begin = (uintptr_t) archive;

    if (archive == NULL) {
        return INITRAMFS_ERROR_INVALID_ARGUMENT;
    }
    if (archive_size == 0 || archive_size > UINTPTR_MAX - begin) {
        return INITRAMFS_ERROR_OUT_OF_RANGE;
    }

    initramfs_range_begin = begin;
    initramfs_range_end = begin + archive_size;
    return INITRAMFS_SUCCESS;
}

const char *initramfs_error_string(initramfs_error_t error)
{
    if (error == INITRAMFS_END) {
        return "End of archive.";
    }

    if (error >= INITRAMFS_SUCCESS) {
        return "Unknown initramfs error.";
    }

    size_t index = error_code_to_index(error);

    if (index >= INITRAMFS_ERROR_COUNT) {
        return "Unknown initramfs error.";
    }

    return initramfs_error_messages[index];
}

const uint8_t *initramfs_begin(void)
{
    return (const uint8_t *) initramfs_range_begin;
}

initramfs_error_t initramfs_next(const uint8_t **cursor, initramfs_file_t *file)
{
    const uint8_t *entry;
    unsigned long name_size;
    unsigned long file_size;
    uintptr_t name_begin;
    uintptr_t name_end;
    uintptr_t data_begin;
    uintptr_t data_end;
    uintptr_t next_entry;

    if (cursor == NULL || file == NULL) {
        return INITRAMFS_ERROR_INVALID_ARGUMENT;
    }

    if (initramfs_range_begin == 0) {
        return INITRAMFS_ERROR_UNAVAILABLE;
    }
    if (*cursor == NULL) {
        return INITRAMFS_END;
    }

    entry = *cursor;
    if (!range_contains((uintptr_t) entry, sizeof(cpio_newc_header_t))) {
        return INITRAMFS_ERROR_OUT_OF_RANGE;
    }

    const char *magic = (const char *) entry + offsetof(cpio_newc_header_t, c_magic);
    const char *namesize = (const char *) entry + offsetof(cpio_newc_header_t, c_namesize);
    const char *filesize = (const char *) entry + offsetof(cpio_newc_header_t, c_filesize);

    if (strncmp(magic, CPIO_NEWC_MAGIC, sizeof(CPIO_NEWC_MAGIC) - 1) != 0) {
        return INITRAMFS_ERROR_INVALID_MAGIC;
    }

    if (!strntoul(namesize, CPIO_NEWC_HEX_FIELD_SIZE, 16, &name_size) ||
        !strntoul(filesize, CPIO_NEWC_HEX_FIELD_SIZE, 16, &file_size)) {
        return INITRAMFS_ERROR_INVALID_FORMAT;
    }

    name_begin = (uintptr_t) entry + sizeof(cpio_newc_header_t);
    name_end = name_begin + name_size;
    if (!range_contains(name_begin, name_size)) {
        return INITRAMFS_ERROR_OUT_OF_RANGE;
    }
    if (name_size == 0 || ((const char *) name_begin)[name_size - 1] != '\0') {
        return INITRAMFS_ERROR_INVALID_FORMAT;
    }

    /* Entry padding is relative to the archive, even at an unaligned load address. */
    data_begin = initramfs_range_begin +
                 align_up(name_end - initramfs_range_begin, CPIO_NEWC_ALIGNMENT);
    if (!range_contains(data_begin, file_size)) {
        return INITRAMFS_ERROR_OUT_OF_RANGE;
    }
    data_end = data_begin + file_size;
    next_entry = initramfs_range_begin +
                 align_up(data_end - initramfs_range_begin, CPIO_NEWC_ALIGNMENT);
    if (next_entry > initramfs_range_end) {
        return INITRAMFS_ERROR_OUT_OF_RANGE;
    }

    if (strcmp("TRAILER!!!", (const char *) name_begin) == 0) {
        if (file_size != 0) {
            return INITRAMFS_ERROR_INVALID_FORMAT;
        }
        *cursor = NULL;
        return INITRAMFS_END;
    }

    file->name = (const char *) name_begin;
    file->name_size = name_size;
    file->data = (const uint8_t *) data_begin;
    file->size = file_size;
    *cursor = (const uint8_t *) next_entry;

    return INITRAMFS_SUCCESS;
}

bool initramfs_path_matches(const char *query, const char *archive_name)
{
    if (strcmp(query, archive_name) == 0) {
        return true;
    }

    if (archive_name[0] == '.' && archive_name[1] == '/') {
        return strcmp(query, archive_name + 2) == 0;
    }

    if (query[0] == '.' && query[1] == '/') {
        return strcmp(query + 2, archive_name) == 0;
    }

    return false;
}

static bool range_contains(uintptr_t begin, uintptr_t size)
{
    uintptr_t end = begin + size;

    if (end < begin) {
        return false;
    }

    return begin >= initramfs_range_begin && end <= initramfs_range_end;
}
