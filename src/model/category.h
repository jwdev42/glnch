/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

/* A set of freedesktop.org main categories, one bit each. */
typedef uint32_t CategoryMask;

size_t category_count(void);

/* `index` must be below category_count(). */
CategoryMask category_bit(size_t index);
const char *category_label(size_t index);

/* Collect the main categories in a NULL-terminated list, ignoring all others. */
CategoryMask category_mask_from_names(const char *const *names);
