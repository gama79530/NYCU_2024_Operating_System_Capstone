#include "allocator.h"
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

/***** Private function declarations *****/

/** Bridge the printf library's putc callback to mini UART output. */
static void printf_putc(void *context, char c);

/** Discover and map the optional boot archive. */
static void init_boot_archive(const fdt_t *fdt);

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
        init_boot_archive(&boot_fdt);
    }
    shell_run(error == FDT_SUCCESS ? &boot_fdt : NULL);

    return;
}

static void printf_putc(void *context, char c)
{
    (void) context;
    mini_uart_putc(c);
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

static void init_boot_archive(const fdt_t *fdt)
{
    uintptr_t begin_pa;
    uintptr_t end_pa;
    fdt_error_t error = initramfs_read_range_from_fdt(fdt, &begin_pa, &end_pa);

    if (error == FDT_ERROR_NOT_FOUND) {
        return;
    }
    if (error != FDT_SUCCESS) {
        printf("Initramfs DTB error: %s\n", fdt_error_string(error));
        return;
    }

    if (begin_pa >= end_pa || end_pa > PA_DEVICE_BASE) {
        printf("Initramfs error: %s\n", initramfs_error_string(INITRAMFS_ERROR_OUT_OF_RANGE));
        return;
    }

    initramfs_error_t archive_error =
        initramfs_set_range((const void *) kernel_phys_to_virt(begin_pa), end_pa - begin_pa);
    if (archive_error != INITRAMFS_SUCCESS) {
        printf("Initramfs error: %s\n", initramfs_error_string(archive_error));
    }
}
