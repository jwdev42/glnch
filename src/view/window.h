/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "view_model/app_list.h"

#include <gtk/gtk.h>

/* The launcher window. Floats above everything else if the compositor supports
 * layer-shell, and is an ordinary window otherwise. */
#define LAUNCHER_TYPE_WINDOW (launcher_window_get_type())
G_DECLARE_FINAL_TYPE(LauncherWindow, launcher_window, LAUNCHER, WINDOW, GtkApplicationWindow)

/* The window is made to show the given number of grid columns and rows, both at
 * least 1, as far as the screen has room for them. */
GtkWidget *launcher_window_new(GtkApplication *application, AppList *apps, uint32_t grid_columns,
                               uint32_t grid_rows);
