/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <gio/gio.h>
#include <stdbool.h>

/* Everything that can be shown: the installed applications and their menus. */
typedef struct {
	GPtrArray *entries; /* of DesktopEntry, in no particular order */
	GPtrArray *menus;   /* of AppMenu, each followed by its submenus */
} Catalog;

void catalog_free(Catalog *catalog);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(Catalog, catalog_free)

/*
 * Read menus and applications from the XDG directories in a background thread.
 * `simple` ignores all menu files: there is every application, and one menu for
 * each main category.
 */
void catalog_load_async(bool simple, GCancellable *cancellable, GAsyncReadyCallback callback,
                        gpointer user_data);

/*
 * Returns the catalog, owned by the caller, or NULL if cancelled. `*problem` may
 * be set in either case, see data_dirs_resolve().
 */
Catalog *catalog_load_finish(GAsyncResult *result, GError **problem);
