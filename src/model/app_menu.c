/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/app_menu.h"

struct _AppMenu {
	GObject parent_instance;

	char *name;
	uint32_t depth;
	GHashTable *entries;
};

G_DEFINE_FINAL_TYPE(AppMenu, app_menu, G_TYPE_OBJECT)

static void app_menu_finalize(GObject *object)
{
	AppMenu *self = APP_MENU(object);

	g_free(self->name);
	g_hash_table_unref(self->entries);
	G_OBJECT_CLASS(app_menu_parent_class)->finalize(object);
}

static void app_menu_class_init(AppMenuClass *klass)
{
	G_OBJECT_CLASS(klass)->finalize = app_menu_finalize;
}

static void app_menu_init(AppMenu *self)
{
	self->entries = g_hash_table_new_full(NULL, NULL, g_object_unref, NULL);
}

AppMenu *app_menu_new(const char *name, uint32_t depth, GHashTable *entries)
{
	g_return_val_if_fail(name != NULL && entries != NULL, NULL);

	AppMenu *self = g_object_new(APP_TYPE_MENU, NULL);
	GHashTableIter iter;
	gpointer entry;

	self->name = g_strdup(name);
	self->depth = depth;
	g_hash_table_iter_init(&iter, entries);
	while (g_hash_table_iter_next(&iter, &entry, NULL))
		g_hash_table_add(self->entries, g_object_ref(entry));
	return self;
}

const char *app_menu_get_name(AppMenu *self)
{
	return self->name;
}

uint32_t app_menu_get_depth(AppMenu *self)
{
	return self->depth;
}

bool app_menu_contains(AppMenu *self, DesktopEntry *entry)
{
	return g_hash_table_contains(self->entries, entry);
}
