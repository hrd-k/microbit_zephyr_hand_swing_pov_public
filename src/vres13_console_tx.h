#ifndef VRES13_CONSOLE_TX_H
#define VRES13_CONSOLE_TX_H

#include <stdint.h>
#include <stdbool.h>

/* Thread-context, line-at-a-time ownership for all VRES13 application output. */
void vres13_console_tx_line(const char *format, ...);

struct vres13_console_tx_diagnostics {
	uint32_t attempts;
	uint32_t completions;
	uint32_t active;
};

void vres13_console_tx_get_diagnostics(struct vres13_console_tx_diagnostics *out);
bool vres13_console_tx_try_line(const char *line);

#define VRES13_PRINTK(...) vres13_console_tx_line(__VA_ARGS__)

#endif
