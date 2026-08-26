HOST_CC ?= cc
HOST_CFLAGS := -std=c11 -Wall -Wextra -Werror -pedantic -Iinclude
HOST_SOURCES := source/core/core.c source/core/dns.c
HOST_TEST_BIN := build/host/test_core
APP_NAME := wc24-clock-fix
APP_DIR := dist/apps/$(APP_NAME)
RELEASE_ARCHIVE := dist/release/WC24-Clock-Fix.zip

.PHONY: all test test-c test-python wii icon audit dist release-package clean

all: test wii

test: test-c test-python

test-c: $(HOST_TEST_BIN)
	$(HOST_TEST_BIN)

test-python:
	PYTHONDONTWRITEBYTECODE=1 python3 -m unittest -v tests/test_release.py

wii:
	$(MAKE) --no-print-directory -f Makefile.wii

icon: assets/icon.png

assets/icon.png: assets/icon.svg
	rsvg-convert --width 128 --height 48 --output $@ $<

audit: wii
	python3 tools/audit_elf.py $(APP_NAME).elf \
		--objdump "$(DEVKITPPC)/bin/powerpc-eabi-objdump"

dist: test audit icon README.md meta.xml
	rm -rf $(APP_DIR)
	mkdir -p $(APP_DIR)
	cp $(APP_NAME).dol $(APP_DIR)/boot.dol
	cp meta.xml $(APP_DIR)/meta.xml
	cp assets/icon.png $(APP_DIR)/icon.png

release-package: dist
	mkdir -p $(dir $(RELEASE_ARCHIVE))
	python3 tools/release.py package $(APP_DIR) $(RELEASE_ARCHIVE)

$(HOST_TEST_BIN): tests/test_core.c $(HOST_SOURCES)
	mkdir -p $(dir $@)
	$(HOST_CC) $(HOST_CFLAGS) $^ -o $@

clean:
	rm -rf build dist $(APP_NAME).dol $(APP_NAME).elf
