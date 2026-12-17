#include "config.h"
#include "fdt.h"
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

    error = init_boot_fdt(dtb_addr);
    if (error != FDT_SUCCESS) {
        printf("FDT error: %s\n", fdt_error_string(error));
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
