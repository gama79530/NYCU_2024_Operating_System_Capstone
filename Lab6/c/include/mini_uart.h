#ifndef LAB6_C_MINI_UART_H
#define LAB6_C_MINI_UART_H

#include "types.h"

/** Configure GPIO14/15 and Mini UART for blocking, polled 115200-baud I/O. */
void mini_uart_init(void);

/** Wait for one received character and normalize carriage return to newline. */
char mini_uart_getc(void);

/** Wait for TX space and write a character, expanding newline to CRLF. */
void mini_uart_putc(char c);

/** Write a null-terminated string using mini_uart_putc(). */
void mini_uart_puts(const char *s);

/** Write a null-terminated string followed by a newline. */
void mini_uart_putln(const char *s);

#endif
