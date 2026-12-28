/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "model/app_menu.h"
#include "view_model/app_item.h"

typedef enum {
	APP_LIST_LOADING,  /* discovery is running */
	APP_LIST_READY,    /* there is something to show */
	APP_LIST_NO_APPS,  /* no application was found at all */
	APP_LIST_NO_MATCH, /* query and menus exclude everything */
} AppListState;

/*
 * The searchable list of applications.
 *
 * Emits "notify" for its read-only properties "state" and "error",
 * "selection-changed" when other menus are selected, and "launch-finished" with
 * a gboolean success flag for each launch.
 */
#define APP_TYPE_LIST (app_list_get_type())
G_DECLARE_FINAL_TYPE(AppList, app_list, APP, LIST, GObject)

AppList *app_list_new(void);

/* Find the installed applications and their menus in the background, see
 * catalog_load_async() for `simple`. */
void app_list_load(AppList *self, bool simple);
/* Replace the content with arrays of DesktopEntry and AppMenu, which are not
 * kept. This selects all applications again. */
void app_list_set_content(AppList *self, const GPtrArray *entries, const GPtrArray *menus);

/* The AppItems that pass the filters, in display order. Owned by the list. */
GListModel *app_list_get_items(AppList *self);
AppListState app_list_get_state(AppList *self);
/* The current problem in words, or NULL. */
const char *app_list_get_error(AppList *self);
/* The AppMenus to filter by, each followed by its submenus. Owned by the list. */
GListModel *app_list_get_menus(AppList *self);
/* NULL asks whether all applications are selected, as they are at the start. */
bool app_list_is_selected(AppList *self, AppMenu *menu);

void app_list_set_query(AppList *self, const char *query);
/*
 * React to the user picking a menu: select only that one or, if `combine` is
 * set, add it to or remove it from the selection. NULL stands for all
 * applications, which cannot be combined with anything, so that is ignored.
 */
void app_list_pick_menu(AppList *self, AppMenu *menu, bool combine);
/* Whether items have to be in all selected menus (intersection) or any (union). */
void app_list_set_match_all(AppList *self, bool match_all);

/* Launch an item. Ignored while another launch is in progress. Returns
 * whether a launch was begun. */
bool app_list_launch(AppList *self, AppItem *item, GAppLaunchContext *context);
