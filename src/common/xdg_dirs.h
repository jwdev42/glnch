/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <glib.h>

/*
 * Base directories according to the XDG Base Directory Specification. `value`
 * is that of the environment variable called `variable`, NULL if unset. Unset
 * and empty variables stand for the fallback, relative paths are ignored. All
 * results are canonical, absolute and owned by the caller.
 */

/* For variables that hold one directory. `fallback` is relative to `home`. */
char *xdg_dirs_home(const char *variable, const char *value, const char *home, const char *fallback);

/*
 * For variables that hold a list. The result is NULL-terminated and has no
 * duplicates. `*invalid` is set to the first relative path, if there is any;
 * `invalid` may be NULL.
 */
char **xdg_dirs_list(const char *variable, const char *value, const char *fallback, char **invalid);

/* Put `home` in front of a list, unless the list already begins with it. */
char **xdg_dirs_prepend(const char *home, const char *const *list);

/* Append a subdirectory to each path. */
char **xdg_dirs_below(const char *const *list, const char *subdirectory);
