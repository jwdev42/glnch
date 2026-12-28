/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "view_model/app_item.h"

typedef enum {
	APP_LIST_LOADING,  /* discovery is running */
	APP_LIST_READY,    /* there is something to show */
	APP_LIST_NO_APPS,  /* no application was found at all */
	APP_LIST_NO_MATCH, /* query and categories exclude everything */
} AppListState;

/*
 * The searchable list of applications.
 *
 * Emits "notify" for its read-only properties "state", "error",
 * "available-categories" and "selected-categories", and "launch-finished" with
 * a gboolean success flag for each launch.
 */
#define APP_TYPE_LIST (app_list_get_type())
G_DECLARE_FINAL_TYPE(AppList, app_list, APP, LIST, GObject)

AppList *app_list_new(void);

/* Find the installed applications in the background. */
void app_list_load(AppList *self);
/* Replace the content with an array of DesktopEntry, which is not kept. */
void app_list_set_entries(AppList *self, const GPtrArray *entries);

/* The AppItems that pass the filters, in display order. Owned by the list. */
GListModel *app_list_get_items(AppList *self);
AppListState app_list_get_state(AppList *self);
/* The current problem in words, or NULL. */
const char *app_list_get_error(AppList *self);
/* Every main category that at least one application belongs to. */
CategoryMask app_list_get_available_categories(AppList *self);
/* The categories to filter by. Empty, the default, means all applications. */
CategoryMask app_list_get_categories(AppList *self);

void app_list_set_query(AppList *self, const char *query);
/* An empty mask turns the category filter off. */
void app_list_set_categories(AppList *self, CategoryMask categories);
/*
 * React to the user picking a category: select only that one or, if `combine` is
 * set, add it to or remove it from the selection. An empty mask stands for "all
 * applications", which cannot be combined with anything, so that is ignored.
 */
void app_list_pick_category(AppList *self, CategoryMask category, bool combine);
/* Whether items need all selected categories (intersection) or any (union). */
void app_list_set_match_all(AppList *self, bool match_all);

/* Launch an item. Ignored while another launch is in progress. Returns
 * whether a launch was begun. */
bool app_list_launch(AppList *self, AppItem *item, GAppLaunchContext *context);
