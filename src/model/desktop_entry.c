/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/desktop_entry.h"

struct _DesktopEntry {
	GObject parent_instance;

	char *id;
	char *path;
	char *name;
	char *generic_name;
	char *comment;
	char *icon;
	char **keywords;
	char **categories;
	EntryScope scope;
	EntryOrigin origin;
	bool terminal;
};

G_DEFINE_FINAL_TYPE(DesktopEntry, desktop_entry, G_TYPE_OBJECT)

static void desktop_entry_finalize(GObject *object)
{
	DesktopEntry *self = DESKTOP_ENTRY(object);

	g_free(self->id);
	g_free(self->path);
	g_free(self->name);
	g_free(self->generic_name);
	g_free(self->comment);
	g_free(self->icon);
	g_strfreev(self->keywords);
	g_strfreev(self->categories);
	G_OBJECT_CLASS(desktop_entry_parent_class)->finalize(object);
}

static void desktop_entry_class_init(DesktopEntryClass *klass)
{
	G_OBJECT_CLASS(klass)->finalize = desktop_entry_finalize;
}

static void desktop_entry_init(DesktopEntry *self)
{
	(void)self;
}

/* Like g_strdupv(), but turns NULL into an empty list. */
static char **copy_list(const char *const *list)
{
	return list != NULL ? g_strdupv((char **)list) : g_new0(char *, 1);
}

DesktopEntry *desktop_entry_new(const DesktopEntryInfo *info)
{
	g_return_val_if_fail(info != NULL, NULL);
	g_return_val_if_fail(info->id != NULL && info->path != NULL && info->name != NULL, NULL);

	DesktopEntry *self = g_object_new(DESKTOP_TYPE_ENTRY, NULL);
	self->id = g_strdup(info->id);
	self->path = g_strdup(info->path);
	self->name = g_strdup(info->name);
	self->generic_name = g_strdup(info->generic_name);
	self->comment = g_strdup(info->comment);
	self->icon = g_strdup(info->icon);
	self->keywords = copy_list(info->keywords);
	self->categories = copy_list(info->categories);
	self->scope = info->scope;
	self->origin = info->origin;
	self->terminal = info->terminal;
	return self;
}

const char *desktop_entry_get_id(DesktopEntry *self)
{
	return self->id;
}

const char *desktop_entry_get_path(DesktopEntry *self)
{
	return self->path;
}

const char *desktop_entry_get_name(DesktopEntry *self)
{
	return self->name;
}

const char *desktop_entry_get_generic_name(DesktopEntry *self)
{
	return self->generic_name;
}

const char *desktop_entry_get_comment(DesktopEntry *self)
{
	return self->comment;
}

const char *desktop_entry_get_icon(DesktopEntry *self)
{
	return self->icon;
}

const char *const *desktop_entry_get_keywords(DesktopEntry *self)
{
	return (const char *const *)self->keywords;
}

const char *const *desktop_entry_get_categories(DesktopEntry *self)
{
	return (const char *const *)self->categories;
}

bool desktop_entry_has_category(DesktopEntry *self, const char *category)
{
	return g_strv_contains((const char *const *)self->categories, category);
}

EntryScope desktop_entry_get_scope(DesktopEntry *self)
{
	return self->scope;
}

EntryOrigin desktop_entry_get_origin(DesktopEntry *self)
{
	return self->origin;
}

bool desktop_entry_get_terminal(DesktopEntry *self)
{
	return self->terminal;
}
