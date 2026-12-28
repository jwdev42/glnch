/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "model/desktop_entry.h"

/* A directory to search for desktop files. Only the functions below fill it in. */
typedef struct {
	char *path;
	char *prefix; /* put in front of the desktop file IDs, or NULL */
	bool legacy;  /* leave out subdirectories, add the category "Legacy" */
	EntryScope scope;
	EntryOrigin origin;
} DataRoot;

DataRoot *data_root_new(const char *path, EntryScope scope, EntryOrigin origin);
void data_root_free(DataRoot *root);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(DataRoot, data_root_free)

/* Guess scope and origin from the location. */
DataRoot *data_root_new_for_path(const char *path, const char *home);
/* The same for a directory of an old hierarchy. `prefix` may be NULL. */
DataRoot *data_root_new_legacy(const char *path, const char *prefix, const char *home);

/*
 * Work out the search directories, highest precedence first: the one below
 * `data_home`, then those below `data_dirs`. Directories that do not exist are
 * left out.
 *
 * `data_dirs` are the canonical directories from $XDG_DATA_DIRS and `invalid` is
 * a relative path in that variable or NULL, both as xdg_dirs_list() returns
 * them. The function always returns an array of DataRoot, owned by the caller.
 * If $XDG_DATA_DIRS is misconfigured, `*problem` is set in addition, and the
 * array holds whatever is usable.
 */
GPtrArray *data_dirs_resolve(const char *home, const char *data_home, const char *const *data_dirs,
                             const char *invalid, GError **problem);
