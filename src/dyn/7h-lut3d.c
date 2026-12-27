/*
 * 7h-lut3d - Research Note E01 Safe Hardware 3D-LUT SRAM Probe & .cube Inspector (7Hack v1.0.0)
 * Dynamically linked against camera-native libudd5.so + glibc 2.13 via crt0-dyn.S.
 *
 * Usage:
 *   7h-lut3d inspect <file.cube|builtin:name>     (validates LUT domain/size & samples corners)
 *   7h-lut3d hw-probe <slot=0|1> <out.bin>        (READ-ONLY SRAM dump via d5_ep_3dl_save_lut; camera only)
 */
#define _GNU_SOURCE
#include "nx7.h"
#include "nx7_lv.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Reversed symbols from NX1 build/sysroot/usr/lib/libudd5.so (0x1929c..0x19560):
 *   d5_ep_3dl_save_lut(void *virt_buf, int slot, int fmt, int flags)
 * Note: hardware SMA memory must be DMA-coherent on live camera; --hw-probe checks real hardware safely. */
int d5_ep_3dlut_op_init(void *cfg);
int d5_ep_3dl_save_lut(void *virt_buf, int slot, int fmt, int flags);
void display_version(void);

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "7h-lut3d %s\nusage: 7h-lut3d inspect <cube|builtin:name> | hw-probe <0|1> <out.bin> | --version\n", NX7_VERSION);
        return 2;
    }
    if (!strcmp(argv[1], "--version")) {
        printf("7h-lut3d %s\n", NX7_VERSION);
        display_version();
        return 0;
    }
    if (!strcmp(argv[1], "inspect") && argc >= 3) {
        nx7_lut3d_t lut;
        if (nx7_lut_load_cube(&lut, argv[2]) < 0 && nx7_lut_builtin(&lut, argv[2]) < 0) {
            fprintf(stderr, "7h-lut3d: cannot load '%s'\n", argv[2]);
            return 1;
        }
        size_t max_i = (size_t)lut.size * (size_t)lut.size * (size_t)lut.size - 1;
        printf("lut_ok name=%s size=%d entries=%zu black=(%.3f,%.3f,%.3f) white=(%.3f,%.3f,%.3f)\n",
               lut.name, lut.size, max_i + 1,
               lut.data[0], lut.data[1], lut.data[2],
               lut.data[max_i * 3 + 0], lut.data[max_i * 3 + 1], lut.data[max_i * 3 + 2]);
        nx7_lut_free(&lut);
        return 0;
    }
    if (!strcmp(argv[1], "hw-probe")) {
        fprintf(stderr, "7h-lut3d: hw-probe disabled for safety (requires d5_ep_open + SMA DMA allocator; refusing phys=0)\n");
        return 1;
    }
    return 2;
}
