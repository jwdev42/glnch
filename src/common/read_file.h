/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <gio/gio.h>
#include <stdbool.h>

/*
 * Read a regular file of at most `max_size` bytes that anybody may have put
 * there: never blocks on special files and never reads without bound. `*data`
 * is owned by the caller and has a NUL byte appended, which `*length` does not
 * count.
 */
bool read_file(const char *path, size_t max_size, char **data, size_t *length, GError **error);
