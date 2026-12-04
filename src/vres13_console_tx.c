#include "vres13_console_tx.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include <stdarg.h>
#include <zephyr/sys/atomic.h>

K_MUTEX_DEFINE(vres13_console_tx_mutex);
static atomic_t console_attempts;
static atomic_t console_completions;
static atomic_t console_active;

void vres13_console_tx_line(const char *format, ...)
{
	va_list args;

	/* Every caller is a bounded diagnostic/protocol record in thread context.
	 * Holding one owner across vprintk prevents application records from being
	 * spliced together without adding queues, allocation, or hot-path work. */
	(void)atomic_inc(&console_attempts);
	k_mutex_lock(&vres13_console_tx_mutex, K_FOREVER);
	atomic_set(&console_active, 1);
	va_start(args, format);
	vprintk(format, args);
	va_end(args);
	atomic_set(&console_active, 0);
	k_mutex_unlock(&vres13_console_tx_mutex);
	(void)atomic_inc(&console_completions);
}

void vres13_console_tx_get_diagnostics(struct vres13_console_tx_diagnostics *out)
{
	if (out == NULL) return;
	out->attempts = (uint32_t)atomic_get(&console_attempts);
	out->completions = (uint32_t)atomic_get(&console_completions);
	out->active = (uint32_t)atomic_get(&console_active);
}

bool vres13_console_tx_try_line(const char *line)
{
	if (line == NULL) return false;
	(void)atomic_inc(&console_attempts);
	if (k_mutex_lock(&vres13_console_tx_mutex, K_NO_WAIT) != 0) return false;
	atomic_set(&console_active, 1);
	printk("%s", line);
	atomic_set(&console_active, 0);
	k_mutex_unlock(&vres13_console_tx_mutex);
	(void)atomic_inc(&console_completions);
	return true;
}
