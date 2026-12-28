/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/catalog.h"

#include "model/app_menu.h"
#include "support.h"

static void on_done(GObject *source, GAsyncResult *result, gpointer user_data)
{
	GAsyncResult **out = user_data;
	(void)source;
	*out = g_object_ref(result);
}

static Catalog *load(bool simple, GError **problem)
{
	g_autoptr(GAsyncResult) result = NULL;

	catalog_load_async(simple, NULL, on_done, &result);
	while (result == NULL)
		g_main_context_iteration(NULL, TRUE);
	return catalog_load_finish(result, problem);
}

static void set_path(const char *variable, const char *directory, const char *name)
{
	g_autofree char *path = g_build_filename(directory, name, NULL);
	g_setenv(variable, path, TRUE);
}

static int make_tree(void **state)
{
	if (make_directory(state) != 0)
		return -1;
	set_path("XDG_DATA_HOME", *state, "data");
	set_path("XDG_DATA_DIRS", *state, "sys");
	set_path("XDG_CONFIG_HOME", *state, "config");
	set_path("XDG_CONFIG_DIRS", *state, "etc");
	g_unsetenv("XDG_MENU_PREFIX");
	write_file(*state, "data/applications/a.desktop",
	           "[Desktop Entry]\nType=Application\nExec=sh\nName=A\nCategories=Game;X;\n");
	write_file(*state, "sys/applications/b.desktop", "[Desktop Entry]\nType=Application\nExec=sh\nName=B\n");
	return 0;
}

static void loads_everything(void **state)
{
	g_autoptr(GError) problem = NULL;
	(void)state;

	g_autoptr(Catalog) catalog = load(false, &problem);
	assert_null(problem);
	assert_int_equal(catalog->entries->len, 2);
	assert_int_equal(catalog->menus->len, 1);
}

static void uses_menu_files(void **state)
{
	write_file(*state, "etc/menus/x-applications.menu",
	           "<Menu><Name>R</Name><DefaultAppDirs/><DefaultDirectoryDirs/><Menu><Name>M</Name>"
	           "<Directory>m.directory</Directory><Include><Category>X</Category></Include></Menu></Menu>");
	write_file(*state, "sys/desktop-directories/m.directory", "[Desktop Entry]\nType=Directory\nName=Mine\n");
	write_file(*state, "config/menus/applications-merged/y.menu",
	           "<Menu><Name>R</Name><Menu><Name>N</Name><Include><All/></Include></Menu></Menu>");
	g_setenv("XDG_MENU_PREFIX", "x-", TRUE);

	g_autoptr(Catalog) catalog = load(false, NULL);
	assert_int_equal(catalog->menus->len, 2);
	assert_string_equal(app_menu_get_name(g_ptr_array_index(catalog->menus, 0)), "Mine");
	assert_string_equal(app_menu_get_name(g_ptr_array_index(catalog->menus, 1)), "N");
}

static void ignores_menus_if_simple(void **state)
{
	/* The main menu shows only application A, and the drop-in adds a menu. */
	write_file(*state, "etc/menus/x-applications.menu",
	           "<Menu><Name>R</Name><DefaultAppDirs/><Menu><Name>M</Name>"
	           "<Include><Category>X</Category></Include></Menu></Menu>");
	write_file(*state, "config/menus/applications-merged/y.menu",
	           "<Menu><Name>R</Name><Menu><Name>N</Name><Include><Category>X</Category></Include></Menu></Menu>");
	g_setenv("XDG_MENU_PREFIX", "x-", TRUE);

	g_autoptr(Catalog) normal = load(false, NULL);
	assert_int_equal(normal->entries->len, 1);
	assert_int_equal(normal->menus->len, 2);

	g_autoptr(Catalog) simple = load(true, NULL);
	assert_int_equal(simple->entries->len, 2);
	assert_int_equal(simple->menus->len, 1);
	AppMenu *games = g_ptr_array_index(simple->menus, 0);
	assert_string_equal(app_menu_get_name(games), "Games");
}

static void reports_problems_and_entries(void **state)
{
	g_autoptr(GError) problem = NULL;
	(void)state;

	g_setenv("XDG_DATA_DIRS", "relative:/nonexistent", TRUE);
	g_autoptr(Catalog) catalog = load(false, &problem);
	assert_non_null(problem);
	assert_non_null(catalog);
	assert_int_equal(catalog->entries->len, 1);
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test_setup_teardown(loads_everything, make_tree, remove_directory),
		cmocka_unit_test_setup_teardown(uses_menu_files, make_tree, remove_directory),
		cmocka_unit_test_setup_teardown(ignores_menus_if_simple, make_tree, remove_directory),
		cmocka_unit_test_setup_teardown(reports_problems_and_entries, make_tree, remove_directory),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
