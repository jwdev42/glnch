/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "view_model/app_list.h"

#include "common/fuzzy.h"
#include "model/catalog.h"
#include "model/launch.h"

#include <glib/gi18n.h>
#include <gtk/gtk.h>

/*
 * store (all items) -> filtered -> sorted (what the view shows)
 *
 * Scores are stored in the items. They are updated in one pass whenever the
 * query changes, after which filter and sorter only have to read them.
 */
struct _AppList {
	GObject parent_instance;

	GListStore *store;
	GtkFilter *filter;
	GtkSorter *sorter;
	GtkSortListModel *sorted;

	char **words; /* folded words of the query */
	GListStore *menus;
	GHashTable *selected_menus; /* set of AppMenu; empty means everything */
	bool match_all;

	AppListState state;
	bool loading;
	bool launching;
	char *error;
};

enum { PROP_0, PROP_STATE, PROP_ERROR, N_PROPS };
static GParamSpec *properties[N_PROPS];

enum { SIGNAL_SELECTION_CHANGED, SIGNAL_LAUNCH_FINISHED, N_SIGNALS };
static guint signals[N_SIGNALS];

G_DEFINE_FINAL_TYPE(AppList, app_list, G_TYPE_OBJECT)

static void app_list_get_property(GObject *object, guint id, GValue *value, GParamSpec *pspec)
{
	AppList *self = APP_LIST(object);

	switch (id) {
	case PROP_STATE:
		g_value_set_uint(value, self->state);
		break;
	case PROP_ERROR:
		g_value_set_string(value, self->error);
		break;
	default:
		G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, pspec);
	}
}

static void app_list_finalize(GObject *object)
{
	AppList *self = APP_LIST(object);

	g_clear_object(&self->sorted);
	g_clear_object(&self->sorter);
	g_clear_object(&self->filter);
	g_clear_object(&self->store);
	g_clear_object(&self->menus);
	g_hash_table_unref(self->selected_menus);
	g_strfreev(self->words);
	g_free(self->error);
	G_OBJECT_CLASS(app_list_parent_class)->finalize(object);
}

static void app_list_class_init(AppListClass *klass)
{
	GObjectClass *object_class = G_OBJECT_CLASS(klass);
	const GParamFlags flags = G_PARAM_READABLE | G_PARAM_STATIC_STRINGS | G_PARAM_EXPLICIT_NOTIFY;

	object_class->get_property = app_list_get_property;
	object_class->finalize = app_list_finalize;

	properties[PROP_STATE] = g_param_spec_uint("state", NULL, NULL, 0, APP_LIST_NO_MATCH,
	                                           APP_LIST_LOADING, flags);
	properties[PROP_ERROR] = g_param_spec_string("error", NULL, NULL, NULL, flags);
	g_object_class_install_properties(object_class, N_PROPS, properties);

	signals[SIGNAL_SELECTION_CHANGED] = g_signal_new("selection-changed", APP_TYPE_LIST, G_SIGNAL_RUN_LAST,
	                                                 0, NULL, NULL, NULL, G_TYPE_NONE, 0);
	signals[SIGNAL_LAUNCH_FINISHED] = g_signal_new("launch-finished", APP_TYPE_LIST, G_SIGNAL_RUN_LAST, 0,
	                                               NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_BOOLEAN);
}

static gboolean filter_item(gpointer object, gpointer user_data)
{
	AppItem *item = object;
	const AppList *self = user_data;

	if (!app_item_matches(item))
		return FALSE;
	if (g_hash_table_size(self->selected_menus) == 0)
		return TRUE;

	GHashTableIter iter;
	gpointer menu;
	g_hash_table_iter_init(&iter, self->selected_menus);
	while (g_hash_table_iter_next(&iter, &menu, NULL)) {
		bool found = app_menu_contains(menu, app_item_get_entry(item));
		if (found != self->match_all)
			return found;
	}
	return self->match_all;
}

static void app_list_init(AppList *self)
{
	self->store = g_list_store_new(APP_TYPE_ITEM);
	self->menus = g_list_store_new(APP_TYPE_MENU);
	self->selected_menus = g_hash_table_new_full(NULL, NULL, g_object_unref, NULL);
	self->filter = GTK_FILTER(gtk_custom_filter_new(filter_item, self, NULL));
	self->sorter = GTK_SORTER(gtk_custom_sorter_new(app_item_compare, NULL, NULL));
	self->words = g_new0(char *, 1);
	self->state = APP_LIST_LOADING;
	self->loading = true;

	/* Both constructors take ownership of their arguments. */
	GtkFilterListModel *filtered = gtk_filter_list_model_new(
		G_LIST_MODEL(g_object_ref(self->store)), g_object_ref(self->filter));
	self->sorted = gtk_sort_list_model_new(G_LIST_MODEL(filtered), g_object_ref(self->sorter));
}

AppList *app_list_new(void)
{
	return g_object_new(APP_TYPE_LIST, NULL);
}

static void update_state(AppList *self)
{
	AppListState state = APP_LIST_READY;

	if (self->loading)
		state = APP_LIST_LOADING;
	else if (g_list_model_get_n_items(G_LIST_MODEL(self->store)) == 0)
		state = APP_LIST_NO_APPS;
	else if (g_list_model_get_n_items(G_LIST_MODEL(self->sorted)) == 0)
		state = APP_LIST_NO_MATCH;

	if (state != self->state) {
		self->state = state;
		g_object_notify_by_pspec(G_OBJECT(self), properties[PROP_STATE]);
	}
}

static void set_error(AppList *self, const char *message)
{
	/* Messages may contain file names, which can be anything. */
	g_autofree char *text = g_utf8_make_valid(message, -1);

	if (g_set_str(&self->error, text))
		g_object_notify_by_pspec(G_OBJECT(self), properties[PROP_ERROR]);
}

static void selection_changed(AppList *self)
{
	gtk_filter_changed(self->filter, GTK_FILTER_CHANGE_DIFFERENT);
	update_state(self);
	g_signal_emit(self, signals[SIGNAL_SELECTION_CHANGED], 0);
}

void app_list_set_content(AppList *self, const GPtrArray *entries, const GPtrArray *menus)
{
	g_return_if_fail(APP_IS_LIST(self) && entries != NULL && menus != NULL);

	g_autoptr(GPtrArray) items = g_ptr_array_new_with_free_func(g_object_unref);
	for (size_t i = 0; i < entries->len; i++) {
		AppItem *item = app_item_new(g_ptr_array_index(entries, i));
		/* The user may have typed before the applications were found. */
		app_item_update_score(item, (const char *const *)self->words);
		g_ptr_array_add(items, item);
	}

	/* The old menus know nothing about the new applications. */
	bool had_selection = g_hash_table_size(self->selected_menus) > 0;
	g_hash_table_remove_all(self->selected_menus);
	g_list_store_splice(self->store, 0, g_list_model_get_n_items(G_LIST_MODEL(self->store)), items->pdata,
	                    items->len);
	g_list_store_splice(self->menus, 0, g_list_model_get_n_items(G_LIST_MODEL(self->menus)), menus->pdata,
	                    menus->len);

	self->loading = false;
	if (had_selection)
		selection_changed(self);
	update_state(self);
}

static void on_loaded(GObject *source, GAsyncResult *result, gpointer user_data)
{
	g_autoptr(AppList) self = user_data;
	g_autoptr(GError) problem = NULL;
	(void)source;

	g_autoptr(Catalog) catalog = catalog_load_finish(result, &problem);
	if (problem != NULL) {
		g_warning("%s", problem->message);
		set_error(self, problem->message);
	}
	if (catalog != NULL)
		app_list_set_content(self, catalog->entries, catalog->menus);
}

void app_list_load(AppList *self, bool simple)
{
	g_return_if_fail(APP_IS_LIST(self));

	self->loading = true;
	update_state(self);
	catalog_load_async(simple, NULL, on_loaded, g_object_ref(self));
}

GListModel *app_list_get_items(AppList *self)
{
	return G_LIST_MODEL(self->sorted);
}

AppListState app_list_get_state(AppList *self)
{
	return self->state;
}

const char *app_list_get_error(AppList *self)
{
	return self->error;
}

GListModel *app_list_get_menus(AppList *self)
{
	return G_LIST_MODEL(self->menus);
}

bool app_list_is_selected(AppList *self, AppMenu *menu)
{
	return menu != NULL ? g_hash_table_contains(self->selected_menus, menu)
	                    : g_hash_table_size(self->selected_menus) == 0;
}

static char **split_query(const char *query)
{
	g_autoptr(GStrvBuilder) builder = g_strv_builder_new();
	g_autofree char *folded = fuzzy_fold(query);
	g_auto(GStrv) parts = g_strsplit_set(folded, " \t\r\n", -1);

	for (char **p = parts; *p != NULL; p++) {
		if (**p != '\0')
			g_strv_builder_add(builder, *p);
	}
	return g_strv_builder_end(builder);
}

void app_list_set_query(AppList *self, const char *query)
{
	g_return_if_fail(APP_IS_LIST(self) && query != NULL);

	g_auto(GStrv) words = split_query(query);
	if (g_strv_equal((const char *const *)words, (const char *const *)self->words))
		return;
	g_strfreev(self->words);
	self->words = g_steal_pointer(&words);

	guint n = g_list_model_get_n_items(G_LIST_MODEL(self->store));
	for (guint i = 0; i < n; i++) {
		g_autoptr(AppItem) item = g_list_model_get_item(G_LIST_MODEL(self->store), i);
		app_item_update_score(item, (const char *const *)self->words);
	}
	gtk_filter_changed(self->filter, GTK_FILTER_CHANGE_DIFFERENT);
	gtk_sorter_changed(self->sorter, GTK_SORTER_CHANGE_DIFFERENT);
	update_state(self);
}

void app_list_pick_menu(AppList *self, AppMenu *menu, bool combine)
{
	g_return_if_fail(APP_IS_LIST(self) && (menu == NULL || APP_IS_MENU(menu)));

	if (combine) {
		if (menu == NULL)
			return;
		if (!g_hash_table_remove(self->selected_menus, menu))
			g_hash_table_add(self->selected_menus, g_object_ref(menu));
	} else {
		guint n_wanted = menu != NULL ? 1 : 0;
		if (g_hash_table_size(self->selected_menus) == n_wanted && app_list_is_selected(self, menu))
			return;
		g_hash_table_remove_all(self->selected_menus);
		if (menu != NULL)
			g_hash_table_add(self->selected_menus, g_object_ref(menu));
	}
	selection_changed(self);
}

void app_list_set_match_all(AppList *self, bool match_all)
{
	g_return_if_fail(APP_IS_LIST(self));

	if (match_all == self->match_all)
		return;
	self->match_all = match_all;
	gtk_filter_changed(self->filter, GTK_FILTER_CHANGE_DIFFERENT);
	update_state(self);
}

static void on_launched(GObject *source, GAsyncResult *result, gpointer user_data)
{
	g_autoptr(AppList) self = user_data;
	g_autoptr(GError) error = NULL;
	const char *name = desktop_entry_get_name(DESKTOP_ENTRY(source));

	bool ok = launch_entry_finish(result, &error);
	self->launching = false;
	if (!ok) {
		g_autofree char *message = g_strdup_printf(_("Cannot launch %s: %s"), name, error->message);
		g_warning("%s", message);
		set_error(self, message);
	}
	g_signal_emit(self, signals[SIGNAL_LAUNCH_FINISHED], 0, (gboolean)ok);
}

bool app_list_launch(AppList *self, AppItem *item, GAppLaunchContext *context)
{
	g_return_val_if_fail(APP_IS_LIST(self) && APP_IS_ITEM(item), false);

	if (self->launching)
		return false;
	self->launching = true;
	launch_entry_async(app_item_get_entry(item), context, NULL, on_launched, g_object_ref(self));
	return true;
}
