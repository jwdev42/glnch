/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "model/desktop_entry.h"

/* A menu that can be shown. Immutable, so instances may be handed from one
 * thread to another. */
#define APP_TYPE_MENU (app_menu_get_type())
G_DECLARE_FINAL_TYPE(AppMenu, app_menu, APP, MENU, GObject)

/* `entries` is a set of DesktopEntry, which is copied. It includes those of all
 * submenus. */
AppMenu *app_menu_new(const char *name, uint32_t depth, GHashTable *entries);

const char *app_menu_get_name(AppMenu *self);
/* How many menus this one is nested in. */
uint32_t app_menu_get_depth(AppMenu *self);
bool app_menu_contains(AppMenu *self, DesktopEntry *entry);
