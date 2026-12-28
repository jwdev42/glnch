/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "view_model/app_list.h"

#include <gtk/gtk.h>

/* The sidebar: one toggle per category and the switch between any and all. */
#define CATEGORY_TYPE_BAR (category_bar_get_type())
G_DECLARE_FINAL_TYPE(CategoryBar, category_bar, CATEGORY, BAR, GtkBox)

GtkWidget *category_bar_new(AppList *apps);
