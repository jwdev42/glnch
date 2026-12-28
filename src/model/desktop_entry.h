/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <glib-object.h>
#include <stdbool.h>

typedef enum { SCOPE_USER, SCOPE_GLOBAL } EntryScope;
typedef enum { ORIGIN_NATIVE, ORIGIN_FLATPAK } EntryOrigin;

/* Everything needed to create an entry. Strings are copied; those marked
 * optional may be NULL. */
typedef struct {
	const char *id;
	const char *path;
	const char *name;
	const char *generic_name;    /* optional */
	const char *comment;         /* optional */
	const char *icon;            /* optional */
	const char *const *keywords;   /* optional */
	const char *const *categories; /* optional */
	EntryScope scope;
	EntryOrigin origin;
	bool terminal;
} DesktopEntryInfo;

/* An application that can be shown and launched. Immutable, so instances may
 * be handed from one thread to another. */
#define DESKTOP_TYPE_ENTRY (desktop_entry_get_type())
G_DECLARE_FINAL_TYPE(DesktopEntry, desktop_entry, DESKTOP, ENTRY, GObject)

DesktopEntry *desktop_entry_new(const DesktopEntryInfo *info);

const char *desktop_entry_get_id(DesktopEntry *self);
const char *desktop_entry_get_path(DesktopEntry *self);
const char *desktop_entry_get_name(DesktopEntry *self);
const char *desktop_entry_get_generic_name(DesktopEntry *self);
const char *desktop_entry_get_comment(DesktopEntry *self);
const char *desktop_entry_get_icon(DesktopEntry *self);
const char *const *desktop_entry_get_keywords(DesktopEntry *self); /* never NULL */
/* All categories in the file, registered or not; never NULL. */
const char *const *desktop_entry_get_categories(DesktopEntry *self);
bool desktop_entry_has_category(DesktopEntry *self, const char *category);
EntryScope desktop_entry_get_scope(DesktopEntry *self);
EntryOrigin desktop_entry_get_origin(DesktopEntry *self);
bool desktop_entry_get_terminal(DesktopEntry *self);
