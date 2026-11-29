#include "types.h"
#include "mini_uart.h"
#include "printf.h"

/***** Private constants *****/

/***** Private types *****/

/***** Private data *****/

/***** Private function declarations *****/

/* Bridge the printf library's putc callback to mini UART output. */
static void printf_putc(void *context, char c);

/* Kernel C entry point after early assembly boot. */
void main(uint64_t dtb_addr);

/***** Function implementations *****/

void main(uint64_t dtb_addr)
{
    /* initialization */
    mini_uart_init();
    init_printf(NULL, printf_putc);

    printf("Hello\n");
    while(true){
        mini_uart_putc(mini_uart_getc());
    }

    return;
}

static void printf_putc(void *context, char c)
{
    (void) context;
    mini_uart_putc(c);
}