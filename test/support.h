/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

/* cmocka.h needs these headers, in this order. */
#include <setjmp.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#include <cmocka.h>

#include <gio/gio.h>
#include <glib/gstdio.h>

/* Write `text` to a file below `directory`, creating parent directories. */
static inline void write_file(const char *directory, const char *name, const char *text)
{
	g_autofree char *path = g_build_filename(directory, name, NULL);
	g_autofree char *parent = g_path_get_dirname(path);

	assert_int_equal(g_mkdir_with_parents(parent, 0700), 0);
	assert_true(g_file_set_contents(path, text, -1, NULL));
}

static inline void remove_tree(const char *path)
{
	if (!g_file_test(path, G_FILE_TEST_IS_SYMLINK) && g_file_test(path, G_FILE_TEST_IS_DIR)) {
		g_autoptr(GDir) directory = g_dir_open(path, 0, NULL);
		const char *name;
		while (directory != NULL && (name = g_dir_read_name(directory)) != NULL) {
			g_autofree char *child = g_build_filename(path, name, NULL);
			remove_tree(child);
		}
	}
	g_remove(path);
}

/* cmocka fixtures: *state is the path of a fresh temporary directory. */
static inline int make_directory(void **state)
{
	*state = g_dir_make_tmp("glnch-test-XXXXXX", NULL);
	return *state != NULL ? 0 : -1;
}

static inline int remove_directory(void **state)
{
	remove_tree(*state);
	g_free(*state);
	return 0;
}
