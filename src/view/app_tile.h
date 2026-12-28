/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "view_model/app_item.h"

#include <gtk/gtk.h>

/* A grid cell: icon, name and badges of one application. */
#define APP_TYPE_TILE (app_tile_get_type())
G_DECLARE_FINAL_TYPE(AppTile, app_tile, APP, TILE, GtkBox)

GtkWidget *app_tile_new(void);
void app_tile_set_item(AppTile *self, AppItem *item);
