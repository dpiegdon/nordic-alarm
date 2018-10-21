
#include <unistd.h>
#include <cstdio>
#include <cerrno>

#include "nrfx_uarte.h"

#include "uart.h"
#include "syscalls.h"

static SSD1306I2cDisplay * syscall_display = NULL;

void syscalls_set_display(SSD1306I2cDisplay * new_display)
{
	printf("Setting new syscall display.\r\n");
	syscall_display = new_display;
}


extern "C"
__attribute__((used))
int _write_r(struct _reent *r, int file, char *data, int len)
{
	(void)r;
	(void)file;

	if(file != STDOUT_FILENO)
		return -ENODEV;

	if(syscall_display) {
		return syscall_display->Write(data, len);
	} else {
		if(NRFX_SUCCESS != nrfx_uarte_tx(&uart0, (unsigned char*)data, len))
			return -EINVAL;

		return len;
	}
}

extern "C"
__attribute__((used))
int _read_r(struct _reent *r, int file, char *data, int len)
{
	(void)r;
	(void)file;

	if(file != STDIN_FILENO)
		return -ENODEV;

	if(NRFX_SUCCESS != nrfx_uarte_rx(&uart0, (unsigned char*)data, len))
		return -EINVAL;

	return len;
}

