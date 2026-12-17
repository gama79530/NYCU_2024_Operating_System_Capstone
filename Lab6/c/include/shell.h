#ifndef LAB6_C_SHELL_H
#define LAB6_C_SHELL_H

#include "fdt.h"

/**
 * Run the polling shell with supported commands; this loop does not return.
 * Mini UART and the printf output callback must already be initialized.
 * fdt may be NULL; a supplied context and its blob must remain readable.
 */
void shell_run(const fdt_t *fdt);

#endif
