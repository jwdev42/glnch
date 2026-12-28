/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "model/menu_tree.h"

/*
 * The menu to use if no menu file is installed: one submenu for each registered
 * main category, and the applications without any in the root menu. Drop-in
 * files are merged into it as into any other menu.
 */
MenuNode *virtual_menu_new(void);
