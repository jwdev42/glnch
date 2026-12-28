/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "model/desktop_entry.h"

/* A directory to search for desktop files. */
typedef struct {
	char *path;
	EntryScope scope;
	EntryOrigin origin;
} DataRoot;

DataRoot *data_root_new(const char *path, EntryScope scope, EntryOrigin origin);
void data_root_free(DataRoot *root);

/*
 * Work out the search directories, highest precedence first: the local one,
 * then those of $XDG_DATA_DIRS from left to right. Directories that do not
 * exist are left out.
 *
 * `data_home` and `data_dirs` are the values of $XDG_DATA_HOME and
 * $XDG_DATA_DIRS, NULL if unset. The function always returns an array of
 * DataRoot, owned by the caller. If $XDG_DATA_DIRS is empty or misconfigured
 * `*problem` is set in addition, and the array holds whatever is usable.
 */
GPtrArray *data_dirs_resolve(const char *home, const char *data_home, const char *data_dirs,
                             GError **problem);
