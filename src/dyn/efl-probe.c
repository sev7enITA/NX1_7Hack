/*
 * efl-probe - proof of the "camera-dynamic" toolchain (Makefile: DYNAMIC=1). Not shipped.
 *
 * Linked against the camera's own glibc 2.13 and EFL 1.7.99 with toolchain/crt0-dyn.S. Started with the camera's
 * loader under qemu it gets into libelementary: elm_init() runs there and, without an X display, reports it.
 * That is as far as emulation goes: windows, popups and menus need the camera's X server.
 * Only the two simplest Elementary calls are declared by hand: the EFL 1.7.99 headers are not in the rootfs.
 */
#include <stdio.h>
#include <stdlib.h>

int elm_init(int argc, char **argv);
int elm_shutdown(void);

int main(int argc, char **argv)
{
	int r;
	double d = argc + 0.5;
	printf("efl-probe %s: glibc %.1f, DISPLAY=%s\n", NX7_VERSION, d, getenv("DISPLAY") ? getenv("DISPLAY") : "(unset)");
	fflush(stdout);
	r = elm_init(argc, argv);
	printf("elm_init returned %d\n", r);
	fflush(stdout);
	r = elm_shutdown();
	printf("elm_shutdown returned %d\n", r);
	return 0;
}
