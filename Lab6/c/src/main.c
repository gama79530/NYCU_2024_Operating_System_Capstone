#include "types.h"
#include "mini_uart.h"
#include "printf.h"
#include "shell.h"

/***** Private constants *****/

/***** Private types *****/

/***** Private data *****/

/***** Private function declarations *****/

/** Bridge the printf library's putc callback to mini UART output. */
static void printf_putc(void *context, char c);

/***** Function implementations *****/

/** Enter the polling shell after boot.S establishes the high kernel mappings. */
void main(uintptr_t dtb_addr)
{
    /* UART must be ready before it becomes the printf output destination. */
    mini_uart_init();
    init_printf(NULL, printf_putc);

    shell_run();

    return;
}

static void printf_putc(void *context, char c)
{
    (void) context;
    mini_uart_putc(c);
}
