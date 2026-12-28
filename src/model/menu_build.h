/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "model/menu_tree.h"

/*
 * Apply a menu, as menu_merge_load() returns it, to the installed applications.
 *
 * `roots` are the DataRoots of the standard directories. Other directories that
 * the menu names are searched as well; `home` helps to tell whose they are.
 *
 * Returns an array of AppMenu, owned by the caller: all menus that are neither
 * hidden nor empty, each followed by its submenus. `*entries` is set to an array
 * of DesktopEntry with every application that is in the menu or its root.
 */
GPtrArray *menu_build(const MenuNode *root, const GPtrArray *roots, const char *home,
                      GPtrArray **entries);
