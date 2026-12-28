/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <glib.h>
#include <stdbool.h>

/* Translate a level name ("error" ... "debug"). Returns false if unknown. */
bool log_parse_level(const char *name, GLogLevelFlags *level);

/*
 * Install the structured log writer. Messages less severe than `level` are
 * dropped. `path` may be NULL to log to stderr. GLib accepts a writer only
 * once per process, so this must be called at most once.
 */
bool log_init(const char *path, GLogLevelFlags level, GError **error);
