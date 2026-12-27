# Samsung NX1 7Hack - top-level build
# Native code is cross-compiled for the camera (ARMv7-A, armel, glibc 2.13).
# Use ./toolchain/build.sh <target> on macOS; inside Linux you can call make directly.

CROSS    ?= arm-linux-gnueabi-
CC       := $(CROSS)gcc
SYSROOT  ?= build/sysroot
FW       ?= firmware/nx1.bin
VERSION  := $(shell cat VERSION)
CFLAGS   ?= -O2 -Wall -Wextra -march=armv7-a -mfloat-abi=softfp -mfpu=neon -mtune=cortex-a9 \
            -DNX7_VERSION=\"$(VERSION)\" -Isrc/common
# Link against the camera's own glibc: use its sysroot when available, else a
# static-free dynamic link with the camera's interpreter path.
LDFLAGS  ?= -no-pie -Wl,-dynamic-linker,/lib/ld-2.13.so $(if $(wildcard $(SYSROOT)/lib),--sysroot=$(SYSROOT),)

# Default: static binaries (camera kernel is 3.5.0, static glibc needs >= 3.2 - verified on fw 1.41).
# No threads in any of our binaries (0.8): a static glibc with pthreads was never run on the camera.
ifneq ($(DYNAMIC),1)
LDFLAGS  := -static
endif

# Camera-dynamic builds (make DYNAMIC=1 build/dyn/<name>): against the camera's own glibc 2.13, EFL 1.7.99,
# libjpeg.so.8, and libudd5.so (build/sysroot), with our start code toolchain/crt0-dyn.S instead of Debian's crt
# files (which require GLIBC_2.34). Soft/hard float tags in NX1 sysroot .so files are EABI5 without VFP ABI tag,
# and libgcc integer helpers satisfy 64-bit div/mod without needing GLIBC > 2.13.
LIBGCC   := $(shell $(CC) -print-libgcc-file-name)
DYN_BASE := $(SYSROOT)/lib/libm.so.6 $(SYSROOT)/lib/libc.so.6
DYN_EFL  := $(SYSROOT)/usr/lib/libelementary.so.1 $(SYSROOT)/usr/lib/libevas.so.1 $(SYSROOT)/usr/lib/libecore.so.1 \
            $(SYSROOT)/usr/lib/libecore_input.so.1 $(SYSROOT)/usr/lib/libecore_x.so.1 $(DYN_BASE)
DYN_JPEG := $(SYSROOT)/usr/lib/libjpeg.so.8 $(DYN_BASE)
DYN_VIEW := $(SYSROOT)/usr/lib/libelementary.so.1 $(SYSROOT)/usr/lib/libevas.so.1 $(SYSROOT)/usr/lib/libecore.so.1 \
            $(SYSROOT)/usr/lib/libecore_input.so.1 $(SYSROOT)/usr/lib/libecore_x.so.1 $(SYSROOT)/usr/lib/libjpeg.so.8 $(DYN_BASE)
DYN_UDD5 := $(SYSROOT)/usr/lib/libudd5.so $(DYN_BASE)
DYNFLAGS := -O2 -Wall -Wextra -march=armv7-a -mfloat-abi=softfp -mfpu=neon -mtune=cortex-a9 -no-pie -fno-pie -nostartfiles -nostdlib \
            -DNX7_VERSION=\"$(VERSION)\" -Isrc/common -Ibuild/dyn/inc \
            -Wl,--dynamic-linker,/lib/ld-2.13.so -Wl,-rpath-link,$(SYSROOT)/usr/lib -Wl,-rpath-link,$(SYSROOT)/lib

COMMON   := src/common/nx7.c
LV_SRCS  := src/common/nx7_lv.c
LV_MODS  := build/bin/7h-vision build/bin/7h-holygrail build/bin/7h-precapture
MODS     := $(patsubst src/mods/%.c,build/bin/%,$(wildcard src/mods/*.c))
DYN_ALL  := $(if $(wildcard $(SYSROOT)/lib/libc.so.6),build/dyn/7h-hud build/dyn/7h-stack build/dyn/7h-lut3d build/dyn/7h-menu build/dyn/7h-popup build/dyn/7h-button build/dyn/7h-viewer build/dyn/7h-ota-verify,)

.PHONY: all dyn test sysroot fw-info sdcard clean vendor run-cam
all: $(MODS) $(DYN_ALL)
dyn: build/dyn/efl-probe build/dyn/7h-hud build/dyn/7h-stack build/dyn/7h-lut3d build/dyn/7h-menu build/dyn/7h-popup build/dyn/7h-button build/dyn/7h-viewer build/dyn/7h-ota-verify

# VERSION is a prerequisite: a version bump rebuilds every binary (the version is compiled in)
$(LV_MODS): build/bin/%: src/mods/%.c $(COMMON) $(LV_SRCS) src/common/nx7.h src/common/nx7_lv.h VERSION
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -o $@ $< $(COMMON) $(LV_SRCS) -static -lm
	$(CROSS)strip $@

build/bin/%: src/mods/%.c $(COMMON) src/common/nx7.h VERSION
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -o $@ $< $(COMMON) -static -lm
	$(CROSS)strip $@

build/dyn/inc/gnu/stubs-hard.h:
	@mkdir -p $(dir $@)
	@cp /usr/arm-linux-gnueabi/include/gnu/stubs-soft.h $@ 2>/dev/null || : > $@

build/dyn/7h-hud: src/dyn/7h-hud.c toolchain/crt0-dyn.S $(COMMON) $(LV_SRCS) src/common/nx7.h src/common/nx7_lv.h src/common/nx7_pano.h VERSION build/dyn/inc/gnu/stubs-hard.h
	@mkdir -p $(dir $@)
	$(CC) $(DYNFLAGS) -o $@ toolchain/crt0-dyn.S $< $(COMMON) $(LV_SRCS) $(DYN_EFL) $(LIBGCC)
	$(CROSS)strip --strip-unneeded $@

build/dyn/7h-stack: src/dyn/7h-stack.c toolchain/crt0-dyn.S $(COMMON) $(LV_SRCS) src/common/nx7.h src/common/nx7_lv.h src/common/nx7_pano.h VERSION build/dyn/inc/gnu/stubs-hard.h
	@mkdir -p $(dir $@)
	$(CC) $(DYNFLAGS) -o $@ toolchain/crt0-dyn.S $< $(COMMON) $(LV_SRCS) $(DYN_JPEG) $(LIBGCC)
	$(CROSS)strip --strip-unneeded $@

build/dyn/7h-lut3d: src/dyn/7h-lut3d.c toolchain/crt0-dyn.S $(COMMON) $(LV_SRCS) src/common/nx7.h src/common/nx7_lv.h VERSION build/dyn/inc/gnu/stubs-hard.h
	@mkdir -p $(dir $@)
	$(CC) $(DYNFLAGS) -o $@ toolchain/crt0-dyn.S $< $(COMMON) $(LV_SRCS) $(DYN_UDD5) $(LIBGCC)
	$(CROSS)strip --strip-unneeded $@

build/dyn/7h-menu: src/dyn/7h-menu.c toolchain/crt0-dyn.S src/common/nx7_ui.h src/common/nx7_font_aa.h VERSION build/dyn/inc/gnu/stubs-hard.h
	@mkdir -p $(dir $@)
	$(CC) $(DYNFLAGS) -o $@ toolchain/crt0-dyn.S $< $(DYN_EFL) $(LIBGCC)
	$(CROSS)strip --strip-unneeded $@

build/dyn/7h-popup: src/dyn/7h-popup.c toolchain/crt0-dyn.S src/common/nx7_ui.h src/common/nx7_font_aa.h VERSION build/dyn/inc/gnu/stubs-hard.h
	@mkdir -p $(dir $@)
	$(CC) $(DYNFLAGS) -o $@ toolchain/crt0-dyn.S $< $(DYN_EFL) $(LIBGCC)
	$(CROSS)strip --strip-unneeded $@

build/dyn/7h-button: src/dyn/7h-button.c toolchain/crt0-dyn.S src/common/nx7_ui.h src/common/nx7_font_aa.h VERSION build/dyn/inc/gnu/stubs-hard.h
	@mkdir -p $(dir $@)
	$(CC) $(DYNFLAGS) -o $@ toolchain/crt0-dyn.S $< $(DYN_EFL) $(LIBGCC)
	$(CROSS)strip --strip-unneeded $@

build/dyn/7h-viewer: src/dyn/7h-viewer.c toolchain/crt0-dyn.S src/common/nx7_ui.h src/common/nx7_font_aa.h VERSION build/dyn/inc/gnu/stubs-hard.h
	@mkdir -p $(dir $@)
	$(CC) $(DYNFLAGS) -o $@ toolchain/crt0-dyn.S $< $(DYN_VIEW) $(LIBGCC)
	$(CROSS)strip --strip-unneeded $@

build/dyn/%: src/dyn/%.c toolchain/crt0-dyn.S src/common/nx7.h VERSION build/dyn/inc/gnu/stubs-hard.h
	@mkdir -p $(dir $@)
	$(CC) $(DYNFLAGS) -o $@ toolchain/crt0-dyn.S $< $(DYN_EFL) $(LIBGCC)
	$(CROSS)strip --strip-unneeded $@

test:
	python3 tests/test_slpfw.py
	python3 tests/test_review_session.py
	sh tests/installer/run.sh
	sh tests/test_cutting_edge.sh

# Run a binary under the camera's own glibc (qemu-user via Docker binfmt):  make run-cam BIN=build/bin/7h-ctl ARGS=version
build/dyn/7h-ota-verify: src/dyn/7h-ota-verify.c toolchain/crt0-dyn.S VERSION build/dyn/inc/gnu/stubs-hard.h
	@mkdir -p $(dir $@)
	$(CC) $(DYNFLAGS) -o $@ toolchain/crt0-dyn.S $< $(SYSROOT)/usr/lib/libcrypto.so.1.0.0 $(SYSROOT)/lib/libdl.so.2 $(DYN_BASE) $(LIBGCC)
	$(CROSS)strip --strip-unneeded $@

run-cam:
	$(SYSROOT)/lib/ld-2.13.so --library-path $(SYSROOT)/lib:$(SYSROOT)/usr/lib $(BIN) $(ARGS)

fw-info:
	python3 tools/slpfw.py info $(FW) && python3 tools/slpfw.py verify $(FW)

# Extract the stock rootfs to use as sysroot (camera libs: libprefman, EFL, ...)
sysroot: $(FW)
	python3 tools/slpfw.py extract $(FW) -o build/fw
	tools/mk-sysroot.sh build/fw $(SYSROOT)

# Pull GPLv3 helper binaries (keyscan, mod_gui, popup_*) from the reference repo
vendor:
	tools/vendor.sh

SSH_BUILD ?= build/ssh/dropbear-2026.95

$(SSH_BUILD)/configure: toolchain/fetch-nx1-ssh.sh
	toolchain/fetch-nx1-ssh.sh "$(dir $(SSH_BUILD))"

$(SSH_BUILD)/dropbearmulti: toolchain/build-nx1-ssh.sh $(SSH_BUILD)/configure
	toolchain/build-nx1-ssh.sh "$(SSH_BUILD)"

# Assemble the SD-card payload (no flashing involved)
sdcard: all $(SSH_BUILD)/dropbearmulti
	rm -rf build/sdcard build/NX1-7Hack-$(VERSION)-sdcard.zip
	mkdir -p build/sdcard/7hack/bin
	cp -R sdcard/. build/sdcard/
	mkdir -p build/sdcard/tools
	cp tools/review-session.py build/sdcard/tools/
	cp $(MODS) build/sdcard/7hack/bin/
	cp build/dyn/7h-hud build/dyn/7h-stack build/dyn/7h-lut3d build/dyn/7h-menu build/dyn/7h-popup build/dyn/7h-button build/dyn/7h-viewer build/dyn/7h-ota-verify build/sdcard/7hack/bin/
	cp vendor/bin/busybox vendor/bin/mod_gui vendor/bin/keyscan vendor/bin/popup_ok vendor/bin/popup_entry \
	   vendor/bin/popup_timeout vendor/bin/focus_buttons vendor/bin/focus_stack vendor/bin/onscreen_key \
	   vendor/bin/shutter_to_rec vendor/bin/mod_lapse vendor/bin/poker build/sdcard/7hack/bin/
	cp "$(SSH_BUILD)/dropbearmulti" build/sdcard/7hack/bin/
	mkdir -p build/sdcard/7hack/LICENSES/dropbear
	cp "$(SSH_BUILD)/LICENSE" build/sdcard/7hack/LICENSES/dropbear/
	echo "$(VERSION)" > build/sdcard/7hack/VERSION
	mkdir -p build/sdcard/7hack/LICENSES/source/nx500_nx1_modding/mod_gui
	cp LICENSES/* build/sdcard/7hack/LICENSES/
	cp LICENSE build/sdcard/7hack/LICENSES/GPL-3.0.txt
	cp vendor/src/LICENSE vendor/src/keyscan.c vendor/src/popup_ok.c vendor/src/popup_entry.c vendor/src/popup_timeout.c \
	   vendor/src/focus_stack.c vendor/src/focus_buttons.c vendor/src/poker.c vendor/src/onscreen_key.c vendor/src/shutter_to_rec.c vendor/src/mod_lapse.c build/sdcard/7hack/LICENSES/source/nx500_nx1_modding/
	cp vendor/src/mod_gui/*.c build/sdcard/7hack/LICENSES/source/nx500_nx1_modding/mod_gui/
	find build/sdcard -name '.*' ! -name . -prune -exec rm -rf {} +
	find build/sdcard -type f -exec chmod 0644 {} +
	find build/sdcard -type f \( -name '*.sh' -o -path '*/7hack/bin/*' -o -path '*/7hack/payload/bin/*' -o -name 'init' -o -name 'on-wake' -o -path '*/cgi-bin/7h' \) -exec chmod 0755 {} +
	cd build/sdcard && zip -qr ../NX1-7Hack-$(VERSION)-sdcard.zip .
	@echo "-> build/NX1-7Hack-$(VERSION)-sdcard.zip"

clean:
	rm -rf build

# Test-only executable. It must never be copied into an SD package.
build/menu-dispatch: tests/menu_dispatch.c src/dyn/7h-menu.c src/common/nx7_ui.h src/common/nx7_font_aa.h VERSION build/dyn/inc/gnu/stubs-hard.h
	$(CC) $(DYNFLAGS) -o $@ toolchain/crt0-dyn.S $< $(DYN_EFL) $(LIBGCC)
