# glnch - GTK based application launcher
# SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
# SPDX-License-Identifier: GPL-3.0-or-later

CC := gcc
PKG_CONFIG ?= pkg-config
GLIB_COMPILE_RESOURCES ?= glib-compile-resources
PREFIX ?= /usr/local
DESTDIR ?=

# gtk4-layer-shell interposes libwayland-client symbols, so it must be linked
# before GTK. Keep it first in this list.
PACKAGES := gtk4-layer-shell-0 gtk4 gio-unix-2.0 glib-2.0
REQUIREMENTS := gtk4-layer-shell-0 >= 1.3.0 gtk4 >= 4.22 gio-unix-2.0 >= 2.88 glib-2.0 >= 2.88

ifeq ($(filter clean,$(MAKECMDGOALS)),)
ifneq ($(shell $(PKG_CONFIG) --exists --print-errors "$(REQUIREMENTS)" && echo ok),ok)
$(error Missing dependencies, see the pkg-config output above)
endif
endif

# Treat library headers as system headers: they do not pass -Wpedantic.
PKG_CFLAGS := $(patsubst -I%,-isystem %,$(shell $(PKG_CONFIG) --cflags $(PACKAGES)))
PKG_LIBS := $(shell $(PKG_CONFIG) --libs $(PACKAGES))
CMOCKA_CFLAGS = $(shell $(PKG_CONFIG) --cflags cmocka)
CMOCKA_LIBS = $(shell $(PKG_CONFIG) --libs cmocka)

CPPFLAGS += -D_GNU_SOURCE -DG_LOG_DOMAIN='"glnch"' -DG_LOG_USE_STRUCTURED -Isrc
BASE_CFLAGS := -std=gnu11 -Wall -Wextra -Wpedantic -MMD -MP $(PKG_CFLAGS)

# Every variant has its own object directory, so flags never mix.
release_FLAGS := -O2 -g
debug_FLAGS := -Og -g3 -fno-omit-frame-pointer -DGLNCH_DEBUG
test_FLAGS := -Og -g3 -fno-omit-frame-pointer -fsanitize=address,undefined \
	-fno-sanitize-recover=undefined

SOURCES := $(wildcard src/*.c src/*/*.c)
RESOURCE_XML := src/view/glnch.gresource.xml
RESOURCE_C := build/generated/resources.c
# Tests cover everything below the view.
TESTED_SOURCES := $(wildcard src/common/*.c src/model/*.c src/view_model/*.c)
TEST_SOURCES := $(wildcard test/*/*.c)
TEST_BINARIES := $(TEST_SOURCES:test/%.c=build/test/bin/%)

.PHONY: all debug test clean install
.DELETE_ON_ERROR:
.SECONDARY:

all: build/release/glnch
debug: build/debug/glnch

# $(1): variant
define VARIANT_RULES
build/$(1)/obj/%.o: src/%.c
	@mkdir -p $$(@D)
	$$(CC) $$(CPPFLAGS) $$(BASE_CFLAGS) $$($(1)_FLAGS) $$(CFLAGS) -c -o $$@ $$<

build/$(1)/obj/resources.o: $$(RESOURCE_C)
	@mkdir -p $$(@D)
	$$(CC) $$(CPPFLAGS) $$(BASE_CFLAGS) $$($(1)_FLAGS) $$(CFLAGS) -c -o $$@ $$<

build/$(1)/glnch: $$(SOURCES:src/%.c=build/$(1)/obj/%.o) build/$(1)/obj/resources.o
	$$(CC) $$($(1)_FLAGS) $$(CFLAGS) $$(LDFLAGS) -o $$@ $$^ $$(PKG_LIBS)
endef
$(foreach variant,release debug test,$(eval $(call VARIANT_RULES,$(variant))))

$(RESOURCE_C): $(RESOURCE_XML) src/view/style.css
	@mkdir -p $(@D)
	$(GLIB_COMPILE_RESOURCES) --sourcedir=src/view --generate-source --c-name glnch --target=$@ $<

build/test/bin/%: test/%.c $(TESTED_SOURCES:src/%.c=build/test/obj/%.o)
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -Itest -DTEST_DATA_DIR='"$(CURDIR)/test/data"' $(BASE_CFLAGS) $(CMOCKA_CFLAGS) \
		$(test_FLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter %.c %.o,$^) $(CMOCKA_LIBS) $(PKG_LIBS)

test: $(TEST_BINARIES)
	@failed=0; for t in $(TEST_BINARIES); do \
		echo "== $$t"; "$$t" || failed=1; \
	done; exit $$failed

install: all
	install -Dm755 build/release/glnch $(DESTDIR)$(PREFIX)/bin/glnch

clean:
	rm -rf build

-include $(wildcard build/*/obj/*.d build/*/obj/*/*.d build/test/bin/*/*.d)
