# BreadSurf 64 Makefile (llvm-mos + 6510 assembly + host C unit tests + c1541 .d81)

CC        ?= cc
MOS_CLANG ?= $(shell command -v mos-c64-clang 2>/dev/null || echo "$(HOME)/.local/llvm-mos/bin/mos-c64-clang")
CL65      ?= $(shell command -v cl65 2>/dev/null)
GRC65     ?= $(shell command -v grc65 2>/dev/null)
C1541     ?= c1541
ifneq ($(C64ERMU_ROOT),)
  C64ERMU ?= $(C64ERMU_ROOT)/builds/sdl-release/c64ermu
else ifneq ($(wildcard ../../c64ermu/builds/sdl-release/c64ermu),)
  C64ERMU ?= ../../c64ermu/builds/sdl-release/c64ermu
else
  C64ERMU ?= c64ermu
endif

HOST_CFLAGS := -std=c99 -Wall -Wextra -Werror -O2 -Iinclude -DBREADSURF_HOST_TEST
C64_CFLAGS  := -Oz -flto -std=c99 -Wall -Wextra -Iinclude

BUILD_DIR   := build
CORE_HDRS   := $(wildcard include/breadsurf/*.h)
HOST_BIN    := $(BUILD_DIR)/host_tests
PRG         := $(BUILD_DIR)/breadsurf.prg
PRG80       := $(BUILD_DIR)/breadsurf80.prg
PRG128      := $(BUILD_DIR)/breadsurf128.prg
DHCP_PRG     := $(BUILD_DIR)/dhcp.prg
SETUP_PRG    := $(BUILD_DIR)/setup.prg
LAUNCHER_PRG := $(BUILD_DIR)/launcher.prg
PROTO_PRG    := $(BUILD_DIR)/protocols.prg
WEB_OVL_RAW := $(BUILD_DIR)/web_ovl.raw
WEB_OVL     := $(BUILD_DIR)/web.ovl
CK_OVL_RAW  := $(BUILD_DIR)/cookies_ovl.raw
CK_OVL      := $(BUILD_DIR)/cookies.ovl
CK_OVL_PRG  := $(BUILD_DIR)/cookies_ovl.d81prg
GOPHER_RAW  := $(BUILD_DIR)/gopher_ovl.raw
GOPHER_OVL  := $(BUILD_DIR)/gopher.ovl
IRC_RAW     := $(BUILD_DIR)/irc_ovl.raw
IRC_OVL     := $(BUILD_DIR)/irc.ovl
FEED_RAW    := $(BUILD_DIR)/feed_ovl.raw
FEED_OVL    := $(BUILD_DIR)/feed.ovl
CSS_RAW     := $(BUILD_DIR)/css_ovl.raw
CSS_OVL     := $(BUILD_DIR)/css.ovl
JS_RAW      := $(BUILD_DIR)/js_ovl.raw
JS_OVL      := $(BUILD_DIR)/js.ovl
NTP_RAW     := $(BUILD_DIR)/ntp_ovl.raw
NTP_OVL     := $(BUILD_DIR)/ntp.ovl
GEOS_CVT    := $(BUILD_DIR)/breadsurf.cvt
D81         := $(BUILD_DIR)/breadsurf.d81
D71         := $(BUILD_DIR)/breadsurf.d71
D64_ZIP     := $(BUILD_DIR)/breadsurf-d64.zip
D64_C64_40  := breadsurf-c64-40.d64
D64_C64_80  := breadsurf-c64-80.d64
D64_C128    := breadsurf-c128-geos.d64

# Resident Core budgets matching physical hardware maps:
#  - 40-col / 128-VDC: .text+.rodata+.data <= $BBFF (46,079 B), .bss/.noinit <= $FFF9 (65,530) under KERNAL ($01=$35).
#  - 80-col: .text+.rodata+.data <= 45,056 B, .noinit <= $C500 (50,432) for >= 768 B stack below Bank 3 ($C800).
#  - Unloaded utilities (DHCP, SETUP, PROTOCOLS): <= 16,384 B (fast stock-1541 boot & 2 Magic Desk 8 KiB banks).
CORE_MAX_BYTES    := 47359
CORE80_MAX_BYTES  := 45056
CORE128_MAX_BYTES := 47359
DHCP_MAX_BYTES     := 16384
SETUP_MAX_BYTES    := 16384
LAUNCHER_MAX_BYTES := 16384
PROTO_MAX_BYTES    := 16384
OVL_MAX_BYTES    := 8192
CK_OVL_MAX_BYTES := 1532

CORE_PORTABLE_SRCS := \
	src/core/url.c \
	src/core/tabs.c \
	src/core/extmem.c \
	src/core/page_cache.c \
	src/core/overlay_mgr.c \
	src/core/sid_sfx.c \
	src/core/bbs_phonebook.c \
	src/core/mouse.c \
	src/core/net_ip.c \
	src/core/bs_cfg.c \
	src/core/cookies.c \
	src/core/style_palette.c \
	src/core/bs_clip.c \
	src/core/web_client.c

HIRES_PORTABLE_SRCS := \
	src/core/hires_gfx.c

M4_PORTABLE_SRCS := \
	src/core/web_m4.c

DHCP_ONLY_HOST_SRCS := \
	src/core/c128_vdc.c \
	src/core/dhcp_client.c \
	src/core/bs_setup.c \
	src/core/m5_protocols.c \
	src/core/irc_client.c \
	src/core/feed_reader.c \
	src/core/bs_hw_css.c \
	src/core/bs_hw_js.c \
	src/core/ntp_client.c \
	src/core/bs_net_cnp.c

DHCP_C64_SRCS := \
	src/asm/c64_hot.S \
	src/core/extmem.c \
	src/core/tabs.c \
	src/core/net_ip.c \
	src/core/bs_cfg.c \
	src/core/bs_setup.c \
	src/core/c128_vdc.c \
	src/core/c64_vdc.c \
	src/core/dhcp_client.c \
	src/core/ntp_client.c \
	src/dhcp/dhcp_main.c

SETUP_C64_SRCS := \
	src/asm/c64_hot.S \
	src/core/extmem.c \
	src/core/tabs.c \
	src/core/bs_cfg.c \
	src/core/bs_setup.c \
	src/core/c128_vdc.c \
	src/core/c64_vdc.c \
	src/setup/setup_main.c

LAUNCHER_C64_SRCS := \
	src/asm/c64_hot.S \
	src/core/extmem.c \
	src/core/tabs.c \
	src/core/bs_cfg.c \
	src/core/bs_setup.c \
	src/core/c128_vdc.c \
	src/core/c64_vdc.c \
	src/launcher/launcher_main.c

C64_ONLY_SRCS := \
	src/asm/c64_hot.S \
	src/asm/c64_cookies_stub.S \
	src/core/c64_ui.c \
	src/core/main.c

C64_80_ONLY_SRCS := \
	src/asm/c64_hot.S \
	src/asm/c64_cookies_stub.S \
	src/asm/c64_hires.S \
	src/core/hires_gfx.c \
	src/core/c64_hires_ui.c \
	src/core/main.c

C128_VDC_ONLY_SRCS := \
	src/asm/c64_hot.S \
	src/asm/c64_cookies_stub.S \
	src/core/c128_vdc.c \
	src/core/c64_vdc.c \
	src/core/c128_vdc_ui.c \
	src/core/main.c

HOST_TEST_SRCS := \
	tests/test_runner.c \
	tests/test_url.c \
	tests/test_tabs.c \
	tests/test_extmem.c \
	tests/test_sid_sfx.c \
	tests/test_mouse.c \
	tests/test_net.c \
	tests/test_html.c \
	tests/test_bbs_phonebook.c \
	tests/test_m3b.c \
	tests/test_m3c.c \
	tests/test_m2b.c \
	tests/test_m4.c \
	tests/test_cookies.c \
	tests/test_style_palette.c \
	tests/test_m6.c \
	tests/test_m6_extras.c \
	tests/test_clip.c \
	tests/test_web_hw.c \
	tests/test_ntp.c \
	tests/test_cnp.c

.PHONY: all test c64 smoke size-check clean

all: test c64

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(HOST_BIN): $(CORE_PORTABLE_SRCS) $(DHCP_ONLY_HOST_SRCS) $(HIRES_PORTABLE_SRCS) $(M4_PORTABLE_SRCS) $(HOST_TEST_SRCS) | $(BUILD_DIR)
	$(CC) $(HOST_CFLAGS) $(CORE_PORTABLE_SRCS) $(DHCP_ONLY_HOST_SRCS) $(HIRES_PORTABLE_SRCS) $(M4_PORTABLE_SRCS) $(HOST_TEST_SRCS) -o $@

test: $(HOST_BIN)
	./$(HOST_BIN)

$(PRG): $(CORE_PORTABLE_SRCS) $(C64_ONLY_SRCS) $(CORE_HDRS) src/c64/breadsurf40.ld | $(BUILD_DIR)
	@if [ ! -x "$(MOS_CLANG)" ]; then \
		echo "ERROR: mos-c64-clang not found! Install llvm-mos-sdk from https://github.com/llvm-mos/llvm-mos-sdk/releases into ~/.local/llvm-mos" >&2; \
		exit 1; \
	fi
	$(MOS_CLANG) $(C64_CFLAGS) -DBREADSURF_KERNAL_BANKED -DBREADSURF_CFG_LITE -T src/c64/breadsurf40.ld $(CORE_PORTABLE_SRCS) $(C64_ONLY_SRCS) -o $@

$(PRG80): $(CORE_PORTABLE_SRCS) $(C64_80_ONLY_SRCS) $(CORE_HDRS) src/c64/breadsurf80.ld | $(BUILD_DIR)
	@if [ ! -x "$(MOS_CLANG)" ]; then \
		echo "ERROR: mos-c64-clang not found! Install llvm-mos-sdk from https://github.com/llvm-mos/llvm-mos-sdk/releases into ~/.local/llvm-mos" >&2; \
		exit 1; \
	fi
	$(MOS_CLANG) $(C64_CFLAGS) -DBREADSURF_80COL -DBREADSURF_NO_TELNET -DBREADSURF_CFG_LITE -T src/c64/breadsurf80.ld $(CORE_PORTABLE_SRCS) $(C64_80_ONLY_SRCS) -o $@

$(PRG128): $(CORE_PORTABLE_SRCS) $(C128_VDC_ONLY_SRCS) $(CORE_HDRS) src/c64/breadsurf128.ld | $(BUILD_DIR)
	@if [ ! -x "$(MOS_CLANG)" ]; then \
		echo "ERROR: mos-c64-clang not found! Install llvm-mos-sdk from https://github.com/llvm-mos/llvm-mos-sdk/releases into ~/.local/llvm-mos" >&2; \
		exit 1; \
	fi
	$(MOS_CLANG) $(C64_CFLAGS) -DBREADSURF_VDC -DBREADSURF_NO_TELNET -DBREADSURF_KERNAL_BANKED -DBREADSURF_CFG_LITE -T src/c64/breadsurf128.ld $(CORE_PORTABLE_SRCS) $(C128_VDC_ONLY_SRCS) -o $@

$(WEB_OVL): src/ovl/web_ovl.c src/ovl/web_ovl.ld src/core/web_m4.c src/core/url.c $(CORE_HDRS) scripts/pack_bsov.py | $(BUILD_DIR)
	@if [ ! -x "$(MOS_CLANG)" ]; then \
		echo "ERROR: mos-c64-clang not found! Install llvm-mos-sdk from https://github.com/llvm-mos/llvm-mos-sdk/releases into ~/.local/llvm-mos" >&2; \
		exit 1; \
	fi
	$(MOS_CLANG) $(C64_CFLAGS) -nostartfiles -Wl,-e,g_web_ovl_table -T src/ovl/web_ovl.ld src/ovl/web_ovl.c src/core/web_m4.c src/core/url.c -o $(WEB_OVL_RAW)
	python3 scripts/pack_bsov.py 0 0x6800 $(WEB_OVL_RAW) $(WEB_OVL)

$(CK_OVL): src/asm/c64_cookies.S src/ovl/cookies_ovl.ld $(CORE_HDRS) scripts/pack_bsov.py | $(BUILD_DIR)
	@if [ ! -x "$(MOS_CLANG)" ]; then \
		echo "ERROR: mos-c64-clang not found! Install llvm-mos-sdk from https://github.com/llvm-mos/llvm-mos-sdk/releases into ~/.local/llvm-mos" >&2; \
		exit 1; \
	fi
	$(MOS_CLANG) $(C64_CFLAGS) -nostartfiles -Wl,-e,bs_cookies_ovl_entry -T src/ovl/cookies_ovl.ld src/asm/c64_cookies.S -o $(CK_OVL_RAW)
	python3 scripts/pack_bsov.py 1 0xD000 $(CK_OVL_RAW) $(CK_OVL)
	python3 -c 'import sys; d=open(sys.argv[1],"rb").read(); open(sys.argv[2],"wb").write(b"\x00\xD0"+d)' $(CK_OVL) $(CK_OVL_PRG)

$(DHCP_PRG): $(DHCP_C64_SRCS) $(CORE_HDRS) | $(BUILD_DIR)
	@if [ ! -x "$(MOS_CLANG)" ]; then \
		echo "ERROR: mos-c64-clang not found! Install llvm-mos-sdk from https://github.com/llvm-mos/llvm-mos-sdk/releases into ~/.local/llvm-mos" >&2; \
		exit 1; \
	fi
	$(MOS_CLANG) $(C64_CFLAGS) -DBREADSURF_DHCP_CLIENT $(DHCP_C64_SRCS) -o $@

$(SETUP_PRG): $(SETUP_C64_SRCS) $(CORE_HDRS) | $(BUILD_DIR)
	@if [ ! -x "$(MOS_CLANG)" ]; then \
		echo "ERROR: mos-c64-clang not found! Install llvm-mos-sdk from https://github.com/llvm-mos/llvm-mos-sdk/releases into ~/.local/llvm-mos" >&2; \
		exit 1; \
	fi
	$(MOS_CLANG) $(C64_CFLAGS) -DBREADSURF_DHCP_CLIENT $(SETUP_C64_SRCS) -o $@

$(LAUNCHER_PRG): $(LAUNCHER_C64_SRCS) $(CORE_HDRS) | $(BUILD_DIR)
	@if [ ! -x "$(MOS_CLANG)" ]; then \
		echo "ERROR: mos-c64-clang not found! Install llvm-mos-sdk from https://github.com/llvm-mos/llvm-mos-sdk/releases into ~/.local/llvm-mos" >&2; \
		exit 1; \
	fi
	$(MOS_CLANG) $(C64_CFLAGS) -DBREADSURF_DHCP_CLIENT $(LAUNCHER_C64_SRCS) -o $@

$(GOPHER_OVL): src/ovl/gopher_ovl.c src/ovl/web_ovl.ld src/core/m5_protocols.c src/core/url.c $(CORE_HDRS) scripts/pack_bsov.py | $(BUILD_DIR)
	@if [ ! -x "$(MOS_CLANG)" ]; then \
		echo "ERROR: mos-c64-clang not found! Install llvm-mos-sdk from https://github.com/llvm-mos/llvm-mos-sdk/releases into ~/.local/llvm-mos" >&2; \
		exit 1; \
	fi
	$(MOS_CLANG) $(C64_CFLAGS) -nostartfiles -Wl,-e,g_gopher_ovl_table -T src/ovl/web_ovl.ld src/ovl/gopher_ovl.c src/core/m5_protocols.c src/core/url.c -o $(GOPHER_RAW)
	python3 scripts/pack_bsov.py 2 0x6800 $(GOPHER_RAW) $(GOPHER_OVL)

$(IRC_OVL): src/ovl/irc_ovl.c src/ovl/web_ovl.ld src/core/irc_client.c $(CORE_HDRS) scripts/pack_bsov.py | $(BUILD_DIR)
	@if [ ! -x "$(MOS_CLANG)" ]; then \
		echo "ERROR: mos-c64-clang not found!" >&2; \
		exit 1; \
	fi
	$(MOS_CLANG) $(C64_CFLAGS) -nostartfiles -Wl,-e,g_irc_ovl_table -T src/ovl/web_ovl.ld src/ovl/irc_ovl.c src/core/irc_client.c -o $(IRC_RAW)
	python3 scripts/pack_bsov.py 3 0x6800 $(IRC_RAW) $(IRC_OVL)

$(FEED_OVL): src/ovl/feed_ovl.c src/ovl/web_ovl.ld src/core/feed_reader.c src/core/url.c $(CORE_HDRS) scripts/pack_bsov.py | $(BUILD_DIR)
	@if [ ! -x "$(MOS_CLANG)" ]; then \
		echo "ERROR: mos-c64-clang not found!" >&2; \
		exit 1; \
	fi
	$(MOS_CLANG) $(C64_CFLAGS) -nostartfiles -Wl,-e,g_feed_ovl_table -T src/ovl/web_ovl.ld src/ovl/feed_ovl.c src/core/feed_reader.c src/core/url.c -o $(FEED_RAW)
	python3 scripts/pack_bsov.py 4 0x6800 $(FEED_RAW) $(FEED_OVL)

$(CSS_OVL): src/ovl/css_ovl.c src/ovl/web_ovl.ld src/core/bs_hw_css.c $(CORE_HDRS) scripts/pack_bsov.py | $(BUILD_DIR)
	@if [ ! -x "$(MOS_CLANG)" ]; then \
		echo "ERROR: mos-c64-clang not found!" >&2; \
		exit 1; \
	fi
	$(MOS_CLANG) $(C64_CFLAGS) -nostartfiles -Wl,-e,bs_css_ovl_entry -T src/ovl/web_ovl.ld src/ovl/css_ovl.c src/core/bs_hw_css.c -o $(CSS_RAW)
	python3 scripts/pack_bsov.py 5 0x6800 $(CSS_RAW) $(CSS_OVL)

$(JS_OVL): src/ovl/js_ovl.c src/ovl/web_ovl.ld src/core/bs_hw_js.c $(CORE_HDRS) scripts/pack_bsov.py | $(BUILD_DIR)
	@if [ ! -x "$(MOS_CLANG)" ]; then \
		echo "ERROR: mos-c64-clang not found!" >&2; \
		exit 1; \
	fi
	$(MOS_CLANG) $(C64_CFLAGS) -nostartfiles -Wl,-e,bs_js_ovl_entry -T src/ovl/web_ovl.ld src/ovl/js_ovl.c src/core/bs_hw_js.c -o $(JS_RAW)
	python3 scripts/pack_bsov.py 6 0x6800 $(JS_RAW) $(JS_OVL)

$(NTP_OVL): src/ovl/ntp_ovl.c src/ovl/web_ovl.ld src/core/ntp_client.c $(CORE_HDRS) scripts/pack_bsov.py | $(BUILD_DIR)
	@if [ ! -x "$(MOS_CLANG)" ]; then \
		echo "ERROR: mos-c64-clang not found!" >&2; \
		exit 1; \
	fi
	$(MOS_CLANG) $(C64_CFLAGS) -nostartfiles -Wl,-e,bs_ntp_ovl_entry -T src/ovl/web_ovl.ld src/ovl/ntp_ovl.c src/core/ntp_client.c -o $(NTP_RAW)
	python3 scripts/pack_bsov.py 7 0x6800 $(NTP_RAW) $(NTP_OVL)

$(GEOS_CVT): src/geos/breadsurf_geos.grc src/geos/breadsurf_geos_main.c src/core/url.c $(CORE_HDRS) | $(BUILD_DIR)
	@if [ -z "$(CL65)" ] || [ -z "$(GRC65)" ]; then \
		echo "ERROR: cc65 (cl65 + grc65) is required to build BreadSurf GEOS (.cvt)" >&2; \
		exit 1; \
	fi
	$(GRC65) -t geos-cbm -o $(BUILD_DIR)/breadsurf_geos_res.h -s $(BUILD_DIR)/breadsurf_geos_res.s src/geos/breadsurf_geos.grc
	$(CL65) -t geos-cbm -O -Iinclude -I$(BUILD_DIR) -DBREADSURF_GEOS $(BUILD_DIR)/breadsurf_geos_res.s src/geos/breadsurf_geos_main.c src/core/url.c -o $@

$(PROTO_PRG): src/m5/m5_companion_main.c src/asm/c64_hot.S src/core/m5_protocols.c src/core/url.c $(CORE_HDRS) | $(BUILD_DIR)
	@if [ ! -x "$(MOS_CLANG)" ]; then \
		echo "ERROR: mos-c64-clang not found! Install llvm-mos-sdk from https://github.com/llvm-mos/llvm-mos-sdk/releases into ~/.local/llvm-mos" >&2; \
		exit 1; \
	fi
	$(MOS_CLANG) $(C64_CFLAGS) src/m5/m5_companion_main.c src/asm/c64_hot.S src/core/m5_protocols.c src/core/url.c -o $@

size-check: $(PRG) $(PRG80) $(PRG128) $(DHCP_PRG) $(SETUP_PRG) $(LAUNCHER_PRG) $(PROTO_PRG) $(WEB_OVL) $(CK_OVL) $(GOPHER_OVL) $(IRC_OVL) $(FEED_OVL) $(CSS_OVL) $(JS_OVL) $(NTP_OVL) $(GEOS_CVT)
	@size=$$(wc -c < $(PRG) | tr -d ' '); \
	echo "BreadSurf Resident Core PRG size: $$size / $(CORE_MAX_BYTES) bytes"; \
	if [ "$$size" -gt "$(CORE_MAX_BYTES)" ]; then \
		echo "ERROR: BreadSurf PRG exceeds $(CORE_MAX_BYTES)-byte budget!" >&2; \
		exit 1; \
	fi; \
	llvm_size="$$(command -v llvm-size 2>/dev/null || echo $(HOME)/.local/llvm-mos/bin/llvm-size)"; \
	if [ -x "$$llvm_size" ] && [ -f "$(PRG).elf" ]; then \
		end40=$$($$llvm_size -A "$(PRG).elf" | awk '$$1==".noinit"{print $$2+$$3}'); \
		echo "BREADSURF40 .noinit end address (under KERNAL): $$end40 / 65530 (\$$FFFA)"; \
		if [ -n "$$end40" ] && [ "$$end40" -gt 65530 ]; then \
			echo "ERROR: BREADSURF40 .noinit overlaps \$$FFFA-\$$FFFF vectors!" >&2; \
			exit 1; \
		fi; \
	fi; \
	size80=$$(wc -c < $(PRG80) | tr -d ' '); \
	echo "BreadSurf 80-Col Hi-Res PRG size: $$size80 / $(CORE80_MAX_BYTES) bytes"; \
	if [ "$$size80" -gt "$(CORE80_MAX_BYTES)" ]; then \
		echo "ERROR: BREADSURF80 PRG exceeds $(CORE80_MAX_BYTES)-byte budget!" >&2; \
		exit 1; \
	fi; \
	if [ -x "$$llvm_size" ] && [ -f "$(PRG80).elf" ]; then \
		end80=$$($$llvm_size -A "$(PRG80).elf" | awk '$$1==".noinit"{print $$2+$$3}'); \
		echo "BREADSURF80 .noinit end address: $$end80 / 50432 (\$$C500)"; \
		if [ -n "$$end80" ] && [ "$$end80" -gt 50432 ]; then \
			echo "ERROR: BREADSURF80 .noinit end exceeds \$$C500 (stack headroom < 768 B)!" >&2; \
			exit 1; \
		fi; \
	fi; \
	size128=$$(wc -c < $(PRG128) | tr -d ' '); \
	echo "BreadSurf 128 VDC PRG size: $$size128 / $(CORE128_MAX_BYTES) bytes"; \
	if [ "$$size128" -gt "$(CORE128_MAX_BYTES)" ]; then \
		echo "ERROR: BREADSURF128 PRG exceeds $(CORE128_MAX_BYTES)-byte budget!" >&2; \
		exit 1; \
	fi; \
	if [ -x "$$llvm_size" ] && [ -f "$(PRG128).elf" ]; then \
		end128=$$($$llvm_size -A "$(PRG128).elf" | awk '$$1==".noinit"{print $$2+$$3}'); \
		echo "BREADSURF128 .noinit end address (below C128 MMU \$$FF00): $$end128 / 65279 (\$$FEFF)"; \
		if [ -n "$$end128" ] && [ "$$end128" -gt 65279 ]; then \
			echo "ERROR: BREADSURF128 .noinit overlaps C128 MMU \$$FF00-\$$FF04!" >&2; \
			exit 1; \
		fi; \
	fi; \
	dsize=$$(wc -c < $(DHCP_PRG) | tr -d ' '); \
	echo "BreadSurf Standalone DHCP PRG size: $$dsize / $(DHCP_MAX_BYTES) bytes"; \
	if [ "$$dsize" -gt "$(DHCP_MAX_BYTES)" ]; then \
		echo "ERROR: DHCP.PRG exceeds $(DHCP_MAX_BYTES)-byte budget!" >&2; \
		exit 1; \
	fi; \
	ssize=$$(wc -c < $(SETUP_PRG) | tr -d ' '); \
	echo "BreadSurf On-Demand SETUP PRG size: $$ssize / $(SETUP_MAX_BYTES) bytes"; \
	if [ "$$ssize" -gt "$(SETUP_MAX_BYTES)" ]; then \
		echo "ERROR: SETUP.PRG exceeds $(SETUP_MAX_BYTES)-byte budget!" >&2; \
		exit 1; \
	fi; \
	lsize=$$(wc -c < $(LAUNCHER_PRG) | tr -d ' '); \
	echo "BreadSurf Smart LAUNCHER PRG size: $$lsize / $(LAUNCHER_MAX_BYTES) bytes"; \
	if [ "$$lsize" -gt "$(LAUNCHER_MAX_BYTES)" ]; then \
		echo "ERROR: LAUNCHER.PRG exceeds $(LAUNCHER_MAX_BYTES)-byte budget!" >&2; \
		exit 1; \
	fi; \
	psize=$$(wc -c < $(PROTO_PRG) | tr -d ' '); \
	echo "BreadSurf M5 PROTOCOLS PRG size: $$psize / $(PROTO_MAX_BYTES) bytes"; \
	if [ "$$psize" -gt "$(PROTO_MAX_BYTES)" ]; then \
		echo "ERROR: PROTOCOLS.PRG exceeds $(PROTO_MAX_BYTES)-byte budget!" >&2; \
		exit 1; \
	fi; \
	osize=$$(wc -c < $(WEB_OVL) | tr -d ' '); \
	echo "BreadSurf WEB.OVL BSOV size: $$osize / $(OVL_MAX_BYTES) bytes"; \
	if [ "$$osize" -gt "$(OVL_MAX_BYTES)" ]; then \
		echo "ERROR: WEB.OVL exceeds $(OVL_MAX_BYTES)-byte budget!" >&2; \
		exit 1; \
	fi; \
	csize=$$(wc -c < $(CK_OVL) | tr -d ' '); \
	echo "BreadSurf COOKIES.OVL BSOV size: $$csize / $(CK_OVL_MAX_BYTES) bytes"; \
	if [ "$$csize" -gt "$(CK_OVL_MAX_BYTES)" ]; then \
		echo "ERROR: COOKIES.OVL exceeds $(CK_OVL_MAX_BYTES)-byte budget!" >&2; \
		exit 1; \
	fi; \
	gsize=$$(wc -c < $(GOPHER_OVL) | tr -d ' '); \
	echo "BreadSurf GOPHER.OVL BSOV size: $$gsize / $(OVL_MAX_BYTES) bytes"; \
	if [ "$$gsize" -gt "$(OVL_MAX_BYTES)" ]; then \
		echo "ERROR: GOPHER.OVL exceeds $(OVL_MAX_BYTES)-byte budget!" >&2; \
		exit 1; \
	fi; \
	isize=$$(wc -c < $(IRC_OVL) | tr -d ' '); \
	echo "BreadSurf IRC.OVL BSOV size: $$isize / $(OVL_MAX_BYTES) bytes"; \
	if [ "$$isize" -gt "$(OVL_MAX_BYTES)" ]; then \
		echo "ERROR: IRC.OVL exceeds $(OVL_MAX_BYTES)-byte budget!" >&2; \
		exit 1; \
	fi; \
	fsize=$$(wc -c < $(FEED_OVL) | tr -d ' '); \
	echo "BreadSurf FEED.OVL BSOV size: $$fsize / $(OVL_MAX_BYTES) bytes"; \
	if [ "$$fsize" -gt "$(OVL_MAX_BYTES)" ]; then \
		echo "ERROR: FEED.OVL exceeds $(OVL_MAX_BYTES)-byte budget!" >&2; \
		exit 1; \
	fi; \
	csssize=$$(wc -c < $(CSS_OVL) | tr -d ' '); \
	echo "BreadSurf CSS.OVL BSOV size: $$csssize / $(OVL_MAX_BYTES) bytes"; \
	if [ "$$csssize" -gt "$(OVL_MAX_BYTES)" ]; then \
		echo "ERROR: CSS.OVL exceeds $(OVL_MAX_BYTES)-byte budget!" >&2; \
		exit 1; \
	fi; \
	jssize=$$(wc -c < $(JS_OVL) | tr -d ' '); \
	echo "BreadSurf JS.OVL BSOV size: $$jssize / $(OVL_MAX_BYTES) bytes"; \
	if [ "$$jssize" -gt "$(OVL_MAX_BYTES)" ]; then \
		echo "ERROR: JS.OVL exceeds $(OVL_MAX_BYTES)-byte budget!" >&2; \
		exit 1; \
	fi; \
	ntpsize=$$(wc -c < $(NTP_OVL) | tr -d ' '); \
	echo "BreadSurf NTP.OVL BSOV size: $$ntpsize / $(OVL_MAX_BYTES) bytes"; \
	if [ "$$ntpsize" -gt "$(OVL_MAX_BYTES)" ]; then \
		echo "ERROR: NTP.OVL exceeds $(OVL_MAX_BYTES)-byte budget!" >&2; \
		exit 1; \
	fi; \
	cvtsize=$$(wc -c < $(GEOS_CVT) | tr -d ' '); \
	echo "BreadSurf GEOS CVT size: $$cvtsize bytes"

$(D81): $(PRG) $(PRG80) $(PRG128) $(DHCP_PRG) $(SETUP_PRG) $(LAUNCHER_PRG) $(PROTO_PRG) $(WEB_OVL) $(CK_OVL) $(GOPHER_OVL) $(IRC_OVL) $(FEED_OVL) $(CSS_OVL) $(JS_OVL) $(NTP_OVL) $(GEOS_CVT) scripts/write_c128_boot_sector.py size-check
	@rm -f $(D81)
	$(C1541) -format "breadsurf 64,bs" d81 $(D81) \
		-write $(PRG) "breadsurf" \
		-write $(PRG80) "breadsurf80" \
		-write $(PRG128) "breadsurf128" \
		-write $(DHCP_PRG) "dhcp" \
		-write $(SETUP_PRG) "setup" \
		-write $(LAUNCHER_PRG) "launcher" \
		-write $(PROTO_PRG) "protocols" \
		-write $(WEB_OVL) "web.ovl" \
		-write $(CK_OVL_PRG) "cookies.ovl" \
		-write $(GOPHER_OVL) "gopher.ovl" \
		-write $(IRC_OVL) "irc.ovl" \
		-write $(FEED_OVL) "feed.ovl" \
		-write $(CSS_OVL) "css.ovl" \
		-write $(JS_OVL) "js.ovl" \
		-write $(NTP_OVL) "ntp.ovl" \
		-write $(GEOS_CVT) "breadsurf.cvt"
	python3 scripts/write_c128_boot_sector.py $(D81) $(PRG128)

$(D71): $(PRG) $(PRG80) $(PRG128) $(DHCP_PRG) $(SETUP_PRG) $(LAUNCHER_PRG) $(PROTO_PRG) $(WEB_OVL) $(CK_OVL) $(GOPHER_OVL) $(IRC_OVL) $(FEED_OVL) $(CSS_OVL) $(JS_OVL) $(NTP_OVL) $(GEOS_CVT) scripts/write_c128_boot_sector.py size-check
	@rm -f $(D71)
	$(C1541) -format "breadsurf 64,bs" d71 $(D71)
	python3 scripts/write_c128_boot_sector.py $(D71) $(PRG128)
	$(C1541) -attach $(D71) \
		-write $(PRG) "breadsurf" \
		-write $(PRG80) "breadsurf80" \
		-write $(PRG128) "breadsurf128" \
		-write $(DHCP_PRG) "dhcp" \
		-write $(SETUP_PRG) "setup" \
		-write $(LAUNCHER_PRG) "launcher" \
		-write $(PROTO_PRG) "protocols" \
		-write $(WEB_OVL) "web.ovl" \
		-write $(CK_OVL_PRG) "cookies.ovl" \
		-write $(GOPHER_OVL) "gopher.ovl" \
		-write $(IRC_OVL) "irc.ovl" \
		-write $(FEED_OVL) "feed.ovl" \
		-write $(CSS_OVL) "css.ovl" \
		-write $(JS_OVL) "js.ovl" \
		-write $(NTP_OVL) "ntp.ovl" \
		-write $(GEOS_CVT) "breadsurf.cvt"

$(D64_ZIP): $(D71) $(PRG) $(PRG80) $(PRG128) $(DHCP_PRG) $(SETUP_PRG) $(LAUNCHER_PRG) $(PROTO_PRG) $(WEB_OVL) $(CK_OVL) $(GOPHER_OVL) $(IRC_OVL) $(FEED_OVL) $(CSS_OVL) $(JS_OVL) $(NTP_OVL) $(GEOS_CVT) scripts/write_c128_boot_sector.py size-check
	@rm -f "$(BUILD_DIR)/$(D64_C64_40)" "$(BUILD_DIR)/$(D64_C64_80)" "$(BUILD_DIR)/$(D64_C128)" "$(D64_ZIP)"
	$(C1541) -format "breadsurf 64-40,40" d64 "$(BUILD_DIR)/$(D64_C64_40)" \
		-write $(PRG) "breadsurf" \
		-write $(LAUNCHER_PRG) "launcher" \
		-write $(DHCP_PRG) "dhcp" \
		-write $(SETUP_PRG) "setup" \
		-write $(PROTO_PRG) "protocols" \
		-write $(WEB_OVL) "web.ovl" \
		-write $(CK_OVL_PRG) "cookies.ovl" \
		-write $(GOPHER_OVL) "gopher.ovl" \
		-write $(IRC_OVL) "irc.ovl" \
		-write $(FEED_OVL) "feed.ovl" \
		-write $(CSS_OVL) "css.ovl" \
		-write $(JS_OVL) "js.ovl" \
		-write $(NTP_OVL) "ntp.ovl"
	$(C1541) -format "breadsurf 64-80,80" d64 "$(BUILD_DIR)/$(D64_C64_80)" \
		-write $(PRG80) "breadsurf80" \
		-write $(LAUNCHER_PRG) "launcher" \
		-write $(DHCP_PRG) "dhcp" \
		-write $(SETUP_PRG) "setup" \
		-write $(PROTO_PRG) "protocols" \
		-write $(WEB_OVL) "web.ovl" \
		-write $(CK_OVL_PRG) "cookies.ovl" \
		-write $(GOPHER_OVL) "gopher.ovl" \
		-write $(IRC_OVL) "irc.ovl" \
		-write $(FEED_OVL) "feed.ovl" \
		-write $(CSS_OVL) "css.ovl" \
		-write $(JS_OVL) "js.ovl" \
		-write $(NTP_OVL) "ntp.ovl"
	$(C1541) -format "breadsurf 128,28" d64 "$(BUILD_DIR)/$(D64_C128)"
	python3 scripts/write_c128_boot_sector.py "$(BUILD_DIR)/$(D64_C128)" $(PRG128)
	$(C1541) -attach "$(BUILD_DIR)/$(D64_C128)" \
		-write $(PRG128) "breadsurf128" \
		-write $(GEOS_CVT) "breadsurf.cvt" \
		-write $(LAUNCHER_PRG) "launcher" \
		-write $(DHCP_PRG) "dhcp" \
		-write $(SETUP_PRG) "setup" \
		-write $(PROTO_PRG) "protocols" \
		-write $(WEB_OVL) "web.ovl" \
		-write $(CK_OVL_PRG) "cookies.ovl" \
		-write $(GOPHER_OVL) "gopher.ovl" \
		-write $(IRC_OVL) "irc.ovl" \
		-write $(FEED_OVL) "feed.ovl" \
		-write $(CSS_OVL) "css.ovl" \
		-write $(JS_OVL) "js.ovl" \
		-write $(NTP_OVL) "ntp.ovl"
	python3 -c 'import os, sys, zipfile; out, bdir = sys.argv[1:3]; names = sys.argv[3:]; \
		zf = zipfile.ZipFile(out, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9); \
		[zf.writestr(zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)), open(os.path.join(bdir, name), "rb").read(), compress_type=zipfile.ZIP_DEFLATED) for name in names]; \
		zf.close()' "$(D64_ZIP)" "$(BUILD_DIR)" "$(D64_C64_40)" "$(D64_C64_80)" "$(D64_C128)"
	python3 tests/test_pack_d64.py

c64: $(D81) $(D71) $(D64_ZIP)

smoke: $(D81)
	@if [ ! -x "$(C64ERMU)" ]; then \
		echo "SKIP: $(C64ERMU) not found; build c64ermu sdl-release to run live smoke test"; \
		exit 0; \
	fi
	$(C64ERMU) -a ../../assets --headless --limit-frames 240 -re reu:2048 --autotype 'LOAD"BREADSURF",8,1\nRUN\n' $(D81)

clean:
	rm -rf $(BUILD_DIR)
