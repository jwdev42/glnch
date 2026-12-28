/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/data_dirs.h"

#include <errno.h>
#include <gio/gio.h>
#include <glib/gi18n.h>
#include <glib/gstdio.h>
#include <unistd.h>

DataRoot *data_root_new(const char *path, EntryScope scope, EntryOrigin origin)
{
	DataRoot *root = g_new0(DataRoot, 1);

	root->path = g_strdup(path);
	root->scope = scope;
	root->origin = origin;
	return root;
}

void data_root_free(DataRoot *root)
{
	if (root == NULL)
		return;
	g_free(root->path);
	g_free(root->prefix);
	g_free(root);
}

static bool is_inside(const char *path, const char *directory)
{
	g_autofree char *canonical = g_canonicalize_filename(directory, "/");
	size_t length = strlen(canonical);

	/* A home of "/" would make every directory a user directory. */
	return length > 1 && g_str_has_prefix(path, canonical) && path[length] == '/';
}

DataRoot *data_root_new_for_path(const char *path, const char *home)
{
	g_return_val_if_fail(path != NULL && home != NULL, NULL);

	EntryScope scope = is_inside(path, home) ? SCOPE_USER : SCOPE_GLOBAL;
	EntryOrigin origin = strstr(path, "/flatpak/exports/share/") != NULL ? ORIGIN_FLATPAK : ORIGIN_NATIVE;
	return data_root_new(path, scope, origin);
}

DataRoot *data_root_new_legacy(const char *path, const char *prefix, const char *home)
{
	g_return_val_if_fail(path != NULL && home != NULL, NULL);

	DataRoot *root = data_root_new_for_path(path, home);
	root->legacy = true;
	root->prefix = g_strdup(prefix);
	return root;
}

static bool contains_path(const GPtrArray *roots, const char *path)
{
	for (size_t i = 0; i < roots->len; i++) {
		const DataRoot *root = g_ptr_array_index(roots, i);
		if (g_str_equal(root->path, path))
			return true;
	}
	return false;
}

/* Append the applications directory below `base`. Returns whether that directory
 * is usable. */
static bool add_root(GPtrArray *roots, const char *base, const char *home, bool local)
{
	g_autofree char *path = g_build_filename(base, "applications", NULL);

	if (contains_path(roots, path))
		return true;
	if (g_access(path, R_OK | X_OK) != 0) {
		int saved_errno = errno;
		if (saved_errno == ENOENT || saved_errno == ENOTDIR)
			g_info("Skipping %s: %s", path, g_strerror(saved_errno));
		else
			g_warning("Skipping %s: %s", path, g_strerror(saved_errno));
		return false;
	}

	DataRoot *root = data_root_new_for_path(path, home);
	if (local)
		root->scope = SCOPE_USER;
	g_ptr_array_add(roots, root);
	return true;
}

GPtrArray *data_dirs_resolve(const char *home, const char *data_home, const char *const *data_dirs,
                             const char *invalid, GError **problem)
{
	g_return_val_if_fail(home != NULL && data_home != NULL && data_dirs != NULL, NULL);

	GPtrArray *roots = g_ptr_array_new_with_free_func((GDestroyNotify)data_root_free);
	bool any_usable = false;

	add_root(roots, data_home, home, true);
	for (; *data_dirs != NULL; data_dirs++) {
		if (add_root(roots, *data_dirs, home, false))
			any_usable = true;
	}

	if (invalid != NULL)
		g_set_error(problem, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
		            _("$XDG_DATA_DIRS is misconfigured, \"%s\" is not an absolute path"), invalid);
	else if (!any_usable)
		g_set_error_literal(problem, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
		                    _("$XDG_DATA_DIRS is misconfigured, none of its directories contains applications"));
	return roots;
}
