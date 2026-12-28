/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "model/menu_tree.h"

/* Where to look. All lists are NULL-terminated, highest precedence first. */
typedef struct {
	const char *prefix;                /* $XDG_MENU_PREFIX or NULL */
	const char *const *menu_dirs;      /* the "menus" directories; if empty, no menu file is read */
	const char *const *app_dirs;       /* for <DefaultAppDirs> */
	const char *const *directory_dirs; /* for <DefaultDirectoryDirs> */
} MenuPaths;

/*
 * Load the application menu, or the virtual menu if there is none, and merge
 * all other files and drop-ins into it. In the result, only these nodes are
 * left: menus with unique names, application and .directory directories in
 * order of rising precedence, .directory files, rules, layouts and the
 * "unallocated" flags. Never fails; problems with single files are logged.
 */
MenuNode *menu_merge_load(const MenuPaths *paths);

/* The steps after all files are loaded. Exposed for tests. */
void menu_merge_consolidate(MenuNode *root, const MenuPaths *paths);
