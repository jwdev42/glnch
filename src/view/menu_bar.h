/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "view_model/app_list.h"

#include <gtk/gtk.h>

/* The sidebar: one toggle per menu, indented like a tree, and the switch between any and all. */
#define MENU_TYPE_BAR (menu_bar_get_type())
G_DECLARE_FINAL_TYPE(MenuBar, menu_bar, MENU, BAR, GtkBox)

GtkWidget *menu_bar_new(AppList *apps);
