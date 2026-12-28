/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "model/desktop_entry.h"

#include <gio/gio.h>

/* An application as the grid shows it, along with its rating for the current
 * search. */
#define APP_TYPE_ITEM (app_item_get_type())
G_DECLARE_FINAL_TYPE(AppItem, app_item, APP, ITEM, GObject)

AppItem *app_item_new(DesktopEntry *entry);

DesktopEntry *app_item_get_entry(AppItem *self);
const char *app_item_get_name(AppItem *self);
/* The comment, else the generic name, else NULL. */
const char *app_item_get_description(AppItem *self);
/* NULL if the application has none. A themed icon may be missing in the theme. */
GIcon *app_item_get_icon(AppItem *self);
CategoryMask app_item_get_categories(AppItem *self);
bool app_item_is_user(AppItem *self);
bool app_item_is_flatpak(AppItem *self);

/*
 * Rate the item against a NULL-terminated list of search words that went
 * through fuzzy_fold(). Every word has to match somewhere. No words match
 * everything equally.
 */
void app_item_update_score(AppItem *self, const char *const *words);
bool app_item_matches(AppItem *self);

/* GCompareDataFunc: best match first, then by name. */
gint app_item_compare(gconstpointer a, gconstpointer b, gpointer user_data);
