/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/data_dirs.h"

#include <errno.h>
#include <gio/gio.h>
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
	g_free(root);
}

static bool is_inside(const char *path, const char *directory)
{
	g_autofree char *canonical = g_canonicalize_filename(directory, "/");
	size_t length = strlen(canonical);

	/* A home of "/" would make every directory a user directory. */
	return length > 1 && g_str_has_prefix(path, canonical) && path[length] == '/';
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

/* Append the applications directory below `base`, which must be absolute.
 * Returns whether that directory is usable. */
static bool add_root(GPtrArray *roots, const char *base, const char *home, bool local)
{
	g_autofree char *canonical = g_canonicalize_filename(base, "/");
	g_autofree char *path = g_build_filename(canonical, "applications", NULL);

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

	EntryScope scope = local || is_inside(path, home) ? SCOPE_USER : SCOPE_GLOBAL;
	EntryOrigin origin = g_str_has_suffix(canonical, "/flatpak/exports/share")
		? ORIGIN_FLATPAK
		: ORIGIN_NATIVE;
	g_ptr_array_add(roots, data_root_new(path, scope, origin));
	return true;
}

static void add_local_root(GPtrArray *roots, const char *home, const char *data_home)
{
	if (data_home != NULL && *data_home != '\0') {
		if (g_path_is_absolute(data_home)) {
			add_root(roots, data_home, home, true);
			return;
		}
		g_warning("Ignoring $XDG_DATA_HOME, \"%s\" is not an absolute path", data_home);
	}

	g_autofree char *fallback = g_build_filename(home, ".local", "share", NULL);
	add_root(roots, fallback, home, true);
}

GPtrArray *data_dirs_resolve(const char *home, const char *data_home, const char *data_dirs,
                             GError **problem)
{
	g_return_val_if_fail(home != NULL, NULL);

	GPtrArray *roots = g_ptr_array_new_with_free_func((GDestroyNotify)data_root_free);
	add_local_root(roots, home, data_home);

	g_auto(GStrv) bases = g_strsplit(data_dirs != NULL ? data_dirs : "", ":", -1);
	const char *relative = NULL;
	bool any_listed = false;
	bool any_usable = false;

	for (char **p = bases; *p != NULL; p++) {
		if (**p == '\0')
			continue;
		any_listed = true;
		if (!g_path_is_absolute(*p)) {
			if (relative == NULL)
				relative = *p;
			continue;
		}
		if (add_root(roots, *p, home, false))
			any_usable = true;
	}

	if (!any_listed)
		g_set_error_literal(problem, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
		                    "$XDG_DATA_DIRS is empty, only local applications can be found");
	else if (relative != NULL)
		g_set_error(problem, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
		            "$XDG_DATA_DIRS is misconfigured, \"%s\" is not an absolute path", relative);
	else if (!any_usable)
		g_set_error_literal(problem, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
		                    "$XDG_DATA_DIRS is misconfigured, none of its directories "
		                    "contains applications");
	return roots;
}
