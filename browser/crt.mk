# Isolated M7b/M7c Cartridge Build & Test Makefile (zero overlap with main build/)

CC       ?= cc
HOST_DIR := build_crt
FRAM_BIN := $(HOST_DIR)/test_fram
CRT_OUT  := $(HOST_DIR)/breadsurf.crt
SRC_DIR  ?= ../../web/site/breadsurf

.PHONY: all test-fram test-pack crt clean

all: test-fram test-pack crt

$(HOST_DIR):
	@mkdir -p $(HOST_DIR)

$(FRAM_BIN): src/core/bs_fram.c tests/test_fram.c include/breadsurf/bs_fram.h | $(HOST_DIR)
	$(CC) -std=c99 -Wall -Wextra -Werror -O2 -Iinclude -DBREADSURF_HOST_TEST \
		src/core/bs_fram.c tests/test_fram.c -o $@

test-fram: $(FRAM_BIN)
	./$(FRAM_BIN)

test-pack:
	python3 -m unittest tests/test_pack_crt.py -v

crt: | $(HOST_DIR)
	python3 scripts/pack_crt.py --input-dir $(SRC_DIR) --output $(CRT_OUT)

clean:
	rm -rf $(HOST_DIR)
