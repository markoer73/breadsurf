# BreadSurf 64/128 Top-Level Makefile

ifneq ($(RETRO_NET_PROXY_DIR),)
  PROXY_DIR ?= $(RETRO_NET_PROXY_DIR)
else ifneq ($(wildcard ../retro-net-proxy/build.sh),)
  PROXY_DIR ?= ../retro-net-proxy
else ifneq ($(wildcard ../../retro-net-proxy/build.sh),)
  PROXY_DIR ?= ../../retro-net-proxy
else
  PROXY_DIR ?= ../retro-net-proxy
endif

.PHONY: all test c64 release stage-web smoke size-check proxy proxy-test proxy-releases proxy-macos-notarize sync-check clean

all: test c64

test:
	$(MAKE) -C browser test

c64:
	$(MAKE) -C browser c64

release:
	./build.sh release

stage-web:
	./build.sh stage-web

size-check:
	$(MAKE) -C browser size-check

smoke:
	$(MAKE) -C browser smoke

proxy:
	$(PROXY_DIR)/build.sh local

proxy-test:
	$(PROXY_DIR)/build.sh test

proxy-releases:
	$(PROXY_DIR)/build.sh all

proxy-macos-notarize:
	$(PROXY_DIR)/build.sh macos -nz --app-store

sync-check:
	$(PROXY_DIR)/build.sh sync-check

clean:
	$(MAKE) -C browser clean
	rm -rf dist
