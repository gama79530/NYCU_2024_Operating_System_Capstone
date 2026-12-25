#include "allocator.h"
#include "buddy.h"
#include "config.h"
#include "fdt.h"
#include "initramfs.h"
#include "mini_uart.h"
#include "printf.h"
#include "shell.h"
#include "types.h"
#include "util.h"

/***** Private constants *****/

/***** Private types *****/

/***** Private data *****/

static fdt_t boot_fdt;

extern char KERNEL_END[];
extern char BSS_BASE[];
extern char BSS_END[];
extern char TABLE_CLEAN_DEST[];
extern char TABLE_CLEAN_END[];

/***** Private function declarations *****/

/** Bridge the printf library's putc callback to mini UART output. */
static void printf_putc(void *context, char c);

/** Map the boot archive described in the DTB. */
static void init_boot_archive(physical_range_t archive);

/** Read RAM from the DTB and pass boot reservations to the buddy allocator. */
static bool init_boot_memory(const fdt_t *fdt, const physical_range_t *archive);

/** Test whether two nonempty half-open physical ranges share any bytes. */
static bool ranges_overlap(physical_range_t first, physical_range_t second);

/** Validate and map the firmware DTB address before initializing the parser. */
static fdt_error_t init_boot_fdt(uintptr_t dtb_pa);

/***** Function implementations *****/

/** Enter the polling shell after boot.S establishes the high kernel mappings. */
void main(uintptr_t dtb_addr)
{
    fdt_error_t error;

    /* UART must be ready before it becomes the printf output destination. */
    mini_uart_init();
    init_printf(NULL, printf_putc);
    simple_allocator_init();

    error = init_boot_fdt(dtb_addr);
    if (error != FDT_SUCCESS) {
        printf("FDT error: %s\n", fdt_error_string(error));
    } else {
        physical_range_t archive;
        bool memory_ready;
        fdt_error_t archive_error =
            initramfs_read_range_from_fdt(&boot_fdt, &archive.begin, &archive.end);

        if (archive_error == FDT_SUCCESS) {
            init_boot_archive(archive);
            memory_ready = init_boot_memory(&boot_fdt, &archive);
        } else if (archive_error == FDT_ERROR_NOT_FOUND) {
            memory_ready = init_boot_memory(&boot_fdt, NULL);
        } else {
            printf("Initramfs DTB error: %s\n", fdt_error_string(archive_error));
            memory_ready = false;
        }
        if (!memory_ready) {
            printf("Buddy allocator initialization failed.\n");
        } else if (!kernel_allocator_init()) {
            printf("Kernel allocator initialization failed.\n");
        }
    }
    shell_run(error == FDT_SUCCESS ? &boot_fdt : NULL);

    return;
}

static void printf_putc(void *context, char c)
{
    (void) context;
    mini_uart_putc(c);
}

static bool init_boot_memory(const fdt_t *fdt, const physical_range_t *archive)
{
    physical_range_t ram;
    uintptr_t dtb_begin = kernel_virt_to_phys((uintptr_t) fdt->base);
    physical_range_t dtb = { dtb_begin, dtb_begin + fdt->total_size };
    physical_range_t heap = {
        kernel_virt_to_phys(simple_allocator_begin()),
        kernel_virt_to_phys(simple_allocator_end()),
    };
    physical_range_t reserved[] = {
        { 0, PAGE_SIZE },
        { PA_KERNEL_STACK_BOTTOM, PA_KERNEL_STACK_TOP },
        { kernel_virt_to_phys(KERNEL_BASE), kernel_virt_to_phys((uintptr_t) KERNEL_END) },
        { kernel_virt_to_phys((uintptr_t) BSS_BASE), kernel_virt_to_phys((uintptr_t) BSS_END) },
        { kernel_virt_to_phys((uintptr_t) TABLE_CLEAN_DEST),
          kernel_virt_to_phys((uintptr_t) TABLE_CLEAN_END) },
        heap,
        dtb,
        { 0, 0 },
    };
    size_t reserved_count = sizeof(reserved) / sizeof(reserved[0]) - 1;

    if (ranges_overlap(heap, dtb) || (archive != NULL && ranges_overlap(heap, *archive))) {
        return false;
    }
    if (archive != NULL) {
        reserved[reserved_count++] = *archive;
    }
    return buddy_read_range_from_fdt(fdt, &ram.begin, &ram.end) == FDT_SUCCESS &&
           buddy_init(ram, reserved, reserved_count);
}

static bool ranges_overlap(physical_range_t first, physical_range_t second)
{
    return first.begin < second.end && second.begin < first.end;
}

static fdt_error_t init_boot_fdt(uintptr_t dtb_pa)
{
    if (dtb_pa == 0) {
        return FDT_ERROR_INVALID_ARGUMENT;
    }
    if (dtb_pa >= PA_DEVICE_BASE) {
        return FDT_ERROR_OUT_OF_RANGE;
    }

    return fdt_init(&boot_fdt, (const void *) kernel_phys_to_virt(dtb_pa),
                    PA_DEVICE_BASE - dtb_pa);
}

static void init_boot_archive(physical_range_t archive)
{
    if (archive.end > PA_DEVICE_BASE) {
        printf("Initramfs error: %s\n", initramfs_error_string(INITRAMFS_ERROR_OUT_OF_RANGE));
        return;
    }

    initramfs_error_t archive_error =
        initramfs_set_range((const void *) kernel_phys_to_virt(archive.begin),
                            archive.end - archive.begin);
    if (archive_error != INITRAMFS_SUCCESS) {
        printf("Initramfs error: %s\n", initramfs_error_string(archive_error));
    }
}
