/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/data_dirs.h"

#include "common/xdg_dirs.h"

#include "support.h"

/* Resolve with $d in the values replaced by the test directory, and render the
 * result as "path scope origin" lines relative to it. */
static char *resolve(const char *directory, const char *data_home, const char *data_dirs, bool *problem)
{
	g_autofree char *home = g_build_filename(directory, "home", NULL);
	g_autoptr(GError) error = NULL;
	GString *dirs = data_dirs != NULL ? g_string_new(data_dirs) : NULL;
	GString *local = data_home != NULL ? g_string_new(data_home) : NULL;

	if (dirs != NULL)
		g_string_replace(dirs, "$d", directory, 0);
	if (local != NULL)
		g_string_replace(local, "$d", directory, 0);

	/* The fallback is a directory without applications, not that of the system. */
	g_autofree char *invalid = NULL;
	g_autofree char *base = xdg_dirs_home("XDG_DATA_HOME", local != NULL ? local->str : NULL, home,
	                                      ".local/share");
	g_auto(GStrv) bases = xdg_dirs_list("XDG_DATA_DIRS", dirs != NULL ? dirs->str : NULL, "/nonexistent",
	                                    &invalid);
	g_autoptr(GPtrArray) roots = data_dirs_resolve(home, base, (const char *const *)bases, invalid, &error);
	assert_non_null(roots);
	*problem = error != NULL;

	GString *text = g_string_new(NULL);
	for (size_t i = 0; i < roots->len; i++) {
		const DataRoot *root = g_ptr_array_index(roots, i);
		assert_true(g_str_has_prefix(root->path, directory));
		g_string_append_printf(text, "%s %s %s\n", root->path + strlen(directory) + 1,
		                       root->scope == SCOPE_USER ? "user" : "global",
		                       root->origin == ORIGIN_FLATPAK ? "flatpak" : "native");
	}
	if (dirs != NULL)
		g_string_free(dirs, TRUE);
	if (local != NULL)
		g_string_free(local, TRUE);
	return g_string_free_and_steal(text);
}

static void check(const char *directory, const char *data_home, const char *data_dirs,
                  bool expect_problem, const char *expected)
{
	bool problem = false;
	g_autofree char *actual = resolve(directory, data_home, data_dirs, &problem);

	assert_string_equal(actual, expected);
	assert_int_equal(problem, expect_problem);
}

static int make_tree(void **state)
{
	static const char *const directories[] = {
		"home/.local/share/applications",
		"home/.local/share/flatpak/exports/share/applications",
		"other/applications",
		"flatpak/exports/share/applications",
		"usr/applications",
		"no-apps",
	};

	if (make_directory(state) != 0)
		return -1;
	for (size_t i = 0; i < G_N_ELEMENTS(directories); i++) {
		g_autofree char *path = g_build_filename(*state, directories[i], NULL);
		if (g_mkdir_with_parents(path, 0700) != 0)
			return -1;
	}
	return 0;
}

#define LOCAL "home/.local/share/applications user native\n"

static void orders_and_classifies(void **state)
{
	check(*state, NULL, "$d/home/.local/share/flatpak/exports/share:$d/flatpak/exports/share:$d/usr", false,
	      LOCAL
	      "home/.local/share/flatpak/exports/share/applications user flatpak\n"
	      "flatpak/exports/share/applications global flatpak\n"
	      "usr/applications global native\n");
}

static void reports_unusable_data_dirs(void **state)
{
	check(*state, NULL, NULL, true, LOCAL);
	check(*state, NULL, "", true, LOCAL);
	check(*state, NULL, ":::", true, LOCAL);
	check(*state, NULL, "$d/missing:$d/no-apps", true, LOCAL);
	check(*state, NULL, "usr:$d/usr", true, LOCAL "usr/applications global native\n");
}

static void tolerates_harmless_oddities(void **state)
{
	check(*state, NULL, "$d/missing:$d/usr", false, LOCAL "usr/applications global native\n");
	check(*state, NULL, ":$d/usr::$d/usr/:", false, LOCAL "usr/applications global native\n");
	check(*state, NULL, "$d/home/.local/share", false, LOCAL);
}

static void resolves_data_home(void **state)
{
	const char *usr = "usr/applications global native\n";
	g_autofree char *fallback = g_strconcat(LOCAL, usr, NULL);
	g_autofree char *custom = g_strconcat("other/applications user native\n", usr, NULL);

	check(*state, "$d/other", "$d/usr", false, custom);
	check(*state, "", "$d/usr", false, fallback);
	check(*state, "relative", "$d/usr", false, fallback);
	/* Set but missing: there is nothing local, which is fine. */
	check(*state, "$d/missing", "$d/usr", false, usr);
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test_setup_teardown(orders_and_classifies, make_tree, remove_directory),
		cmocka_unit_test_setup_teardown(reports_unusable_data_dirs, make_tree, remove_directory),
		cmocka_unit_test_setup_teardown(tolerates_harmless_oddities, make_tree, remove_directory),
		cmocka_unit_test_setup_teardown(resolves_data_home, make_tree, remove_directory),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
