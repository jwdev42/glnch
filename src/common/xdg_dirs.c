/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "common/xdg_dirs.h"

#include <stdbool.h>

static bool is_set(const char *value)
{
	return value != NULL && *value != '\0';
}

char *xdg_dirs_home(const char *variable, const char *value, const char *home, const char *fallback)
{
	g_return_val_if_fail(variable != NULL && home != NULL && fallback != NULL, NULL);

	if (is_set(value)) {
		if (g_path_is_absolute(value))
			return g_canonicalize_filename(value, "/");
		g_warning("Ignoring $%s, \"%s\" is not an absolute path", variable, value);
	}
	g_autofree char *path = g_build_filename(home, fallback, NULL);
	return g_canonicalize_filename(path, "/");
}

static bool contains(const GPtrArray *paths, const char *path)
{
	return g_ptr_array_find_with_equal_func((GPtrArray *)paths, path, g_str_equal, NULL);
}

static void add_paths(GPtrArray *paths, const char *variable, const char *value, char **invalid)
{
	g_auto(GStrv) parts = g_strsplit(value, ":", -1);

	for (char **p = parts; *p != NULL; p++) {
		if (**p == '\0')
			continue;
		if (!g_path_is_absolute(*p)) {
			g_warning("Ignoring \"%s\" in $%s, it is not an absolute path", *p, variable);
			if (invalid != NULL && *invalid == NULL)
				*invalid = g_strdup(*p);
			continue;
		}
		g_autofree char *path = g_canonicalize_filename(*p, "/");
		if (!contains(paths, path))
			g_ptr_array_add(paths, g_steal_pointer(&path));
	}
}

char **xdg_dirs_list(const char *variable, const char *value, const char *fallback, char **invalid)
{
	g_return_val_if_fail(variable != NULL && fallback != NULL, NULL);

	g_autoptr(GPtrArray) paths = g_ptr_array_new_null_terminated(0, g_free, TRUE);
	if (invalid != NULL)
		*invalid = NULL;
	if (is_set(value))
		add_paths(paths, variable, value, invalid);
	/* A list without any valid path is as good as none. */
	if (paths->len == 0)
		add_paths(paths, variable, fallback, NULL);
	return (char **)g_ptr_array_steal(paths, NULL);
}

char **xdg_dirs_prepend(const char *home, const char *const *list)
{
	g_return_val_if_fail(home != NULL && list != NULL, NULL);

	g_autoptr(GStrvBuilder) builder = g_strv_builder_new();
	g_strv_builder_add(builder, home);
	for (; *list != NULL; list++) {
		if (!g_str_equal(*list, home))
			g_strv_builder_add(builder, *list);
	}
	return g_strv_builder_end(builder);
}

char **xdg_dirs_below(const char *const *list, const char *subdirectory)
{
	g_return_val_if_fail(list != NULL && subdirectory != NULL, NULL);

	g_autoptr(GStrvBuilder) builder = g_strv_builder_new();
	for (; *list != NULL; list++)
		g_strv_builder_take(builder, g_build_filename(*list, subdirectory, NULL));
	return g_strv_builder_end(builder);
}
