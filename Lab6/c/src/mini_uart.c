#include "mini_uart.h"
#include "peripheral.h"
#include "util.h"

/***** Private constants *****/

/***** Private types *****/

/***** Private data *****/

/***** Private function declarations *****/

/* Read one raw byte directly from Mini UART, waiting until data is ready. */
static char mini_uart_getb_polling(void);

/* Write one raw byte directly to Mini UART, waiting until TX is ready. */
static void mini_uart_putb_polling(char c);

/***** Function implementations *****/

void mini_uart_init(void)
{
    uint32_t selector;

    /* Map Mini UART to GPIO14 and GPIO15 using alternative function 5. */
    selector = get32(GPFSEL1);
    selector &= ~((7 << 12) | (7 << 15));
    selector |= (2 << 12) | (2 << 15);
    put32(GPFSEL1, selector);

    /* Disable GPIO pull-up/down and latch that setting into GPIO14/15. */
    put32(GPPUD, 0);
    data_sync_barrier();
    /* The GPIO pull-control signal requires at least 150 setup cycles. */
    wait_cycles(150);
    put32(GPPUDCLK0, (1 << 14) | (1 << 15));
    data_sync_barrier();
    /* Hold the clock signal long enough for the GPIO pads to sample it. */
    wait_cycles(150);
    /* Remove the clock signal after the pull setting has been applied. */
    put32(GPPUDCLK0, 0);

    put32(AUX_ENABLES, AUX_IRQ_MINI_UART); /* Enable Mini UART register access. */
    put32(AUX_MU_CNTL, 0);                 /* Disable RX/TX while configuring. */
    put32(AUX_MU_LCR, 3);                  /* Use 8-bit data mode. */
    put32(AUX_MU_MCR, 0);                  /* Keep the RTS line high. */
    put32(AUX_MU_IER, 0);                  /* Disable RX/TX interrupts initially. */
    put32(AUX_MU_IIR, 0xc6);               /* Enable FIFOs and clear RX/TX data. */
    put32(AUX_MU_BAUD, 270);               /* Set 115200 baud at 250 MHz core clock. */
    put32(AUX_MU_CNTL, 3);                 /* Enable the receiver and transmitter. */
}

static char mini_uart_getb_polling(void)
{
    while ((get32(AUX_MU_LSR) & AUX_MU_LSR_DATA_READY) == 0) {
    }

    return (char) (get32(AUX_MU_IO) & 0xff);
}

static void mini_uart_putb_polling(char c)
{
    while ((get32(AUX_MU_LSR) & AUX_MU_LSR_TX_READY) == 0) {
    }

    put32(AUX_MU_IO, (uint8_t) c);
}

char mini_uart_getc(void)
{
    char c = mini_uart_getb_polling();

    return c == '\r' ? '\n' : c;
}

void mini_uart_putc(char c)
{
    if (c == '\n') {
        mini_uart_putb_polling('\r');
    }

    mini_uart_putb_polling(c);
}

void mini_uart_puts(const char *s)
{
    while (*s != '\0') {
        mini_uart_putc(*s++);
    }
}

void mini_uart_putln(const char *s)
{
    mini_uart_puts(s);
    mini_uart_putc('\n');
}
