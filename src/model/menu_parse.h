/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "model/menu_tree.h"

/* Call this in the main thread before menu_parse_file() is used in another. */
void menu_parse_init(void);

/*
 * Read a menu file. Relative paths in it are resolved. Returns the root menu,
 * owned by the caller. An empty file, which some tools create on purpose, is
 * reported as G_MARKUP_ERROR_EMPTY.
 */
MenuNode *menu_parse_file(const char *path, GError **error);
