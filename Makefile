# glnch - GTK based application launcher
# SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
# SPDX-License-Identifier: GPL-3.0-or-later

CC := gcc
PKG_CONFIG ?= pkg-config
GLIB_COMPILE_RESOURCES ?= glib-compile-resources
MSGFMT ?= msgfmt
MSGMERGE ?= msgmerge
XGETTEXT ?= xgettext
PREFIX ?= /usr/local
DESTDIR ?=

# gtk4-layer-shell interposes libwayland-client symbols, so it must be linked
# before GTK. Keep it first in this list.
PACKAGES := gtk4-layer-shell-0 gtk4 gio-unix-2.0 glib-2.0 libxml-2.0
REQUIREMENTS := gtk4-layer-shell-0 >= 1.3.0 gtk4 >= 4.22 gio-unix-2.0 >= 2.88 glib-2.0 >= 2.88 \
	libxml-2.0 >= 2.15
GETTEXT_REQUIREMENT := 0.23

ifeq ($(filter clean,$(MAKECMDGOALS)),)
ifneq ($(shell $(PKG_CONFIG) --exists --print-errors "$(REQUIREMENTS)" && echo ok),ok)
$(error Missing dependencies, see the pkg-config output above)
endif
GETTEXT_VERSION := $(lastword $(shell $(MSGFMT) --version | head -n 1))
# The older of the two versions has to be the required one.
ifneq ($(firstword $(shell printf '%s\n' $(GETTEXT_REQUIREMENT) $(GETTEXT_VERSION) | sort -V)),$(GETTEXT_REQUIREMENT))
$(error gettext >= $(GETTEXT_REQUIREMENT) is required)
endif
endif

# Treat library headers as system headers: they do not pass -Wpedantic.
PKG_CFLAGS := $(patsubst -I%,-isystem %,$(shell $(PKG_CONFIG) --cflags $(PACKAGES)))
PKG_LIBS := $(shell $(PKG_CONFIG) --libs $(PACKAGES))
CMOCKA_CFLAGS = $(shell $(PKG_CONFIG) --cflags cmocka)
CMOCKA_LIBS = $(shell $(PKG_CONFIG) --libs cmocka)

CPPFLAGS += -D_GNU_SOURCE -DG_LOG_DOMAIN='"glnch"' -DG_LOG_USE_STRUCTURED \
	-DGETTEXT_PACKAGE='"glnch"' -Isrc
BASE_CFLAGS := -std=gnu11 -Wall -Wextra -Wpedantic -MMD -MP $(PKG_CFLAGS)

# Every variant has its own object directory, so flags never mix.
release_FLAGS := -O2 -g
debug_FLAGS := -Og -g3 -fno-omit-frame-pointer -DGLNCH_DEBUG
test_FLAGS := -Og -g3 -fno-omit-frame-pointer -fsanitize=address,undefined \
	-fno-sanitize-recover=undefined

# Where the binary looks for translations. The release binary finds them only
# after installation, the others in the build directory.
release_LOCALE_DIR := $(PREFIX)/share/locale
debug_LOCALE_DIR := $(CURDIR)/build/locale
test_LOCALE_DIR := $(CURDIR)/build/locale

SOURCES := $(wildcard src/*.c src/*/*.c)
RESOURCE_XML := src/view/glnch.gresource.xml
RESOURCE_C := build/generated/resources.c
LANGUAGES := $(shell sed -n '/^[a-z]/p' po/LINGUAS)
CATALOGUES := $(LANGUAGES:%=build/locale/%/LC_MESSAGES/glnch.mo)
# Tests cover everything below the view.
TESTED_SOURCES := $(wildcard src/common/*.c src/model/*.c src/view_model/*.c)
TEST_SOURCES := $(wildcard test/*/*.c)
TEST_BINARIES := $(TEST_SOURCES:test/%.c=build/test/bin/%)
TEST_RUNS := $(TEST_BINARIES:%=%.run)

.PHONY: all debug test clean install pot update-po FORCE $(TEST_RUNS)
.DELETE_ON_ERROR:
.SECONDARY:

all: build/release/glnch $(CATALOGUES)
debug: build/debug/glnch $(CATALOGUES)

# $(1): variant
define VARIANT_RULES
build/$(1)/obj/%.o: src/%.c
	@mkdir -p $$(@D)
	$$(CC) $$(CPPFLAGS) $$(BASE_CFLAGS) $$($(1)_FLAGS) $$(CFLAGS) -c -o $$@ $$<

build/$(1)/obj/common/i18n.o: CPPFLAGS += -DGLNCH_LOCALE_DIR='"$($(1)_LOCALE_DIR)"'
build/$(1)/obj/common/i18n.o: build/$(1)/locale_dir

# Changes only if the directory does, for example through another PREFIX.
build/$(1)/locale_dir: FORCE
	@mkdir -p $$(@D)
	@echo '$($(1)_LOCALE_DIR)' | cmp -s - $$@ || echo '$($(1)_LOCALE_DIR)' > $$@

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

build/locale/%/LC_MESSAGES/glnch.mo: po/%.po
	@mkdir -p $(@D)
	$(MSGFMT) --check -o $@ $<

build/test/bin/%: test/%.c $(TESTED_SOURCES:src/%.c=build/test/obj/%.o)
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) -Itest -DTEST_DATA_DIR='"$(CURDIR)/test/data"' $(BASE_CFLAGS) $(CMOCKA_CFLAGS) \
		$(test_FLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter %.c %.o,$^) $(CMOCKA_LIBS) $(PKG_LIBS)

# Each test program is a target of its own, so "make -j" runs them in parallel.
# Use "make -k" to go on after a failure.
test: $(TEST_RUNS)
$(TEST_RUNS): %.run: % $(CATALOGUES)
	@output=$$($< 2>&1); status=$$?; printf '== %s\n%s\n' '$<' "$$output"; exit $$status

# Collect the translatable strings, and add new ones to all translations.
pot:
	$(XGETTEXT) --files-from=po/POTFILES.in --from-code=UTF-8 --keyword=_ --keyword=N_ \
		--keyword=C_:1c,2 --keyword=NC_:1c,2 --package-name=glnch \
		--copyright-holder='Joerg Walter' --output=po/glnch.pot

update-po: pot
	for l in $(LANGUAGES); do $(MSGMERGE) --update --backup=none po/$$l.po po/glnch.pot || exit 1; done

install: all
	install -Dm755 build/release/glnch $(DESTDIR)$(PREFIX)/bin/glnch
	for l in $(LANGUAGES); do \
		install -Dm644 build/locale/$$l/LC_MESSAGES/glnch.mo \
			$(DESTDIR)$(PREFIX)/share/locale/$$l/LC_MESSAGES/glnch.mo || exit 1; \
	done

clean:
	rm -rf build

-include $(wildcard build/*/obj/*.d build/*/obj/*/*.d build/test/bin/*/*.d)
