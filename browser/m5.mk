# Standalone Makefile for BreadSurf 64 M5 Companion Protocol Binaries & Overlays
# Isolated from Makefile while M6 C128 VDC is concurrently in progress (Gate 1).

CC        ?= cc
MOS_CLANG ?= $(shell command -v mos-c64-clang 2>/dev/null || echo "$(HOME)/.local/llvm-mos/bin/mos-c64-clang")
HOST_CFLAGS := -std=c99 -Wall -Wextra -Werror -O2 -Iinclude -DBREADSURF_HOST_TEST
C64_CFLAGS  := -Oz -flto -std=c99 -Wall -Wextra -Iinclude

BUILD_DIR := build
M5_HOST   := $(BUILD_DIR)/test_m5
M5_PRG    := $(BUILD_DIR)/protocols.prg
M5_OVL_RAW := $(BUILD_DIR)/gopher_ovl.raw
M5_OVL    := $(BUILD_DIR)/gopher.ovl

.PHONY: all test c64 size-check clean

all: test c64

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(M5_HOST): src/core/m5_protocols.c src/core/url.c tests/test_m5.c include/breadsurf/m5_protocols.h | $(BUILD_DIR)
	$(CC) $(HOST_CFLAGS) src/core/m5_protocols.c src/core/url.c tests/test_m5.c -o $@

test: $(M5_HOST)
	./$(M5_HOST)

$(M5_PRG): src/m5/m5_companion_main.c src/core/m5_protocols.c src/core/url.c src/asm/c64_hot.S include/breadsurf/m5_protocols.h | $(BUILD_DIR)
	$(MOS_CLANG) $(C64_CFLAGS) src/m5/m5_companion_main.c src/core/m5_protocols.c src/core/url.c src/asm/c64_hot.S -o $@

$(M5_OVL_RAW): src/ovl/gopher_ovl.c src/ovl/web_ovl.ld src/core/m5_protocols.c src/core/url.c include/breadsurf/m5_protocols.h | $(BUILD_DIR)
	$(MOS_CLANG) $(C64_CFLAGS) -nostartfiles -Wl,-e,g_gopher_ovl_table -T src/ovl/web_ovl.ld src/ovl/gopher_ovl.c src/core/m5_protocols.c src/core/url.c -o $@

$(M5_OVL): $(M5_OVL_RAW) scripts/pack_bsov.py
	python3 scripts/pack_bsov.py 2 0x6800 $(M5_OVL_RAW) $@

size-check: $(M5_PRG) $(M5_OVL)
	@PSZ=$$(wc -c < $(M5_PRG)); echo "BreadSurf M5 Companion PROTOCOLS.PRG size: $$PSZ / 16384 bytes"; \
	if [ "$$PSZ" -gt 16384 ]; then echo "ERROR: PROTOCOLS.PRG exceeds 16384-byte budget!" >&2; exit 1; fi
	@OSZ=$$(wc -c < $(M5_OVL)); echo "BreadSurf M5 GOPHER.OVL BSOV size: $$OSZ / 8192 bytes"; \
	if [ "$$OSZ" -gt 8192 ]; then echo "ERROR: GOPHER.OVL exceeds 8192-byte budget!" >&2; exit 1; fi

c64: size-check

clean:
	rm -f $(M5_HOST) $(M5_PRG) $(M5_PRG).elf $(M5_OVL_RAW) $(M5_OVL_RAW).elf $(M5_OVL)
