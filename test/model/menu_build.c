/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/menu_build.h"

#include "model/app_menu.h"
#include "model/data_dirs.h"
#include "model/menu_merge.h"
#include "support.h"

#include <locale.h>

static void write_app(const char *directory, const char *file, const char *categories)
{
	g_autofree char *text =
		g_strdup_printf("[Desktop Entry]\nType=Application\nExec=sh\nName=A\nCategories=%s\n", categories);
	write_file(directory, file, text);
}

static gint compare_strings(gconstpointer a, gconstpointer b)
{
	return strcmp(a, b);
}

/* The sorted IDs without extension, of all entries or those in `menu`. */
static char *list_entries(const GPtrArray *entries, AppMenu *menu)
{
	g_autoptr(GPtrArray) ids = g_ptr_array_new_null_terminated(0, g_free, TRUE);

	for (size_t i = 0; i < entries->len; i++) {
		DesktopEntry *entry = g_ptr_array_index(entries, i);
		const char *id = desktop_entry_get_id(entry);
		if (menu == NULL || app_menu_contains(menu, entry))
			g_ptr_array_add(ids, g_strndup(id, strlen(id) - strlen(".desktop")));
	}
	g_ptr_array_sort_values(ids, compare_strings);
	return ids->len > 0 ? g_strjoinv(",", (char **)ids->pdata) : g_strdup("");
}

/* Build "etc/applications.menu", or the virtual menu, with applications from
 * "apps" and "sys". Renders "all; menu=ids; -submenu=ids". */
static char *build(const char *directory)
{
	g_autofree char *menus_dir = g_build_filename(directory, "etc", NULL);
	g_autofree char *apps = g_build_filename(directory, "apps", NULL);
	g_autofree char *sys = g_build_filename(directory, "sys", NULL);
	g_autofree char *descriptions = g_build_filename(directory, "directories", NULL);
	const char *menu_dirs[] = { menus_dir, NULL };
	const char *app_dirs[] = { apps, sys, NULL };
	const char *directory_dirs[] = { descriptions, NULL };
	const MenuPaths paths = {
		.menu_dirs = menu_dirs, .app_dirs = app_dirs, .directory_dirs = directory_dirs,
	};
	g_autoptr(GPtrArray) roots = g_ptr_array_new_with_free_func((GDestroyNotify)data_root_free);
	g_ptr_array_add(roots, data_root_new(apps, SCOPE_USER, ORIGIN_NATIVE));
	g_ptr_array_add(roots, data_root_new(sys, SCOPE_GLOBAL, ORIGIN_NATIVE));

	g_autoptr(MenuNode) root = menu_merge_load(&paths);
	g_autoptr(GPtrArray) entries = NULL;
	g_autoptr(GPtrArray) menus = menu_build(root, roots, "/home/me", &entries);
	g_autofree char *all = list_entries(entries, NULL);
	GString *text = g_string_new(all);

	for (size_t i = 0; i < menus->len; i++) {
		AppMenu *menu = g_ptr_array_index(menus, i);
		g_autofree char *ids = list_entries(entries, menu);
		g_string_append(text, "; ");
		for (uint32_t k = 0; k < app_menu_get_depth(menu); k++)
			g_string_append_c(text, '-');
		g_string_append_printf(text, "%s=%s", app_menu_get_name(menu), ids);
	}
	return g_string_free_and_steal(text);
}

static void check(const char *directory, const char *content, const char *expected)
{
	g_autofree char *text = g_strdup_printf("<Menu><Name>R</Name>%s</Menu>", content);
	write_file(directory, "etc/applications.menu", text);
	g_autofree char *actual = build(directory);
	assert_string_equal(actual, expected);
}

#define MENU(name, content) "<Menu><Name>" name "</Name>" content "</Menu>"
#define DIRS "<DefaultAppDirs/><DefaultDirectoryDirs/>"

static int make_apps(void **state)
{
	if (make_directory(state) != 0)
		return -1;
	write_app(*state, "apps/chess.desktop", "Game;Network;");
	write_app(*state, "apps/mines.desktop", "Game;");
	write_app(*state, "sys/web.desktop", "Network;");
	write_app(*state, "sys/kde/plain.desktop", "");
	return 0;
}

static void check_rule(const char *directory, const char *rules, const char *expected)
{
	g_autofree char *content = g_strdup_printf(DIRS "<Include>%s</Include>", rules);
	check(directory, content, expected);
}

static void applies_matching_rules(void **state)
{
	check_rule(*state, "<Category>Game</Category>", "chess,mines");
	check_rule(*state, "<Category>game</Category>", "");
	check_rule(*state, "<Filename>kde-plain.desktop</Filename>", "kde-plain");
	check_rule(*state, "<Filename>plain.desktop</Filename>", "");
	check_rule(*state, "<All/>", "chess,kde-plain,mines,web");
	check_rule(*state, "<And><Category>Game</Category><Category>Network</Category></And>", "chess");
	check_rule(*state, "<Or><Category>Game</Category><Category>Network</Category></Or>", "chess,mines,web");
	check_rule(*state, "<Not><Category>Game</Category><Category>Network</Category></Not>", "kde-plain");
	check_rule(*state, "<And><Category>Game</Category><Not><Category>Network</Category></Not></And>", "mines");
	/* Several rules without an operator are alternatives. */
	check_rule(*state, "<Filename>web.desktop</Filename><Filename>mines.desktop</Filename>", "mines,web");
}

static void applies_rules_in_order(void **state)
{
	check(*state, DIRS "<Include><All/></Include><Exclude><Category>Game</Category></Exclude>", "kde-plain,web");
	check(*state, DIRS "<Exclude><Category>Game</Category></Exclude><Include><All/></Include>",
	      "chess,kde-plain,mines,web");
	check(*state, DIRS "<Include><All/></Include><Exclude><Category>Game</Category></Exclude>"
	      "<Include><Filename>chess.desktop</Filename></Include>", "chess,kde-plain,web");
}

static void finds_unallocated_applications(void **state)
{
	const char *rest = MENU("Rest", "<OnlyUnallocated/><Include><All/></Include>");
	g_autofree char *content = g_strconcat(DIRS, rest,
		MENU("G", "<Include><Category>Game</Category></Include>"
		     "<Exclude><Filename>mines.desktop</Filename></Exclude>"), NULL);

	/* Excluded applications still count as allocated, so "mines" is nowhere. */
	check(*state, content, "chess,kde-plain,web; G=chess; Rest=kde-plain,web");
}

static void nests_menus(void **state)
{
	check(*state, DIRS MENU("Net", "<Include><Category>Network</Category></Include>"
	                        MENU("Play", "<Include><Category>Game</Category></Include>"))
	      MENU("Empty", MENU("Also empty", "")),
	      "chess,mines,web; Net=chess,mines,web; -Play=chess,mines");
}

static void overrides_applications(void **state)
{
	/* The user hides an application of the system. */
	write_file(*state, "apps/web.desktop", "[Desktop Entry]\nHidden=true\n");
	check_rule(*state, "<Category>Network</Category>", "chess");
	/* A menu can have its own directories, which its parent does not see. */
	write_app(*state, "etc/own/mines.desktop", "Own;");
	write_app(*state, "etc/own/extra.desktop", "Game;");
	check(*state, DIRS "<Include><Category>Own</Category></Include>"
	      MENU("Sub", "<AppDir>own</AppDir><Include><Category>Own</Category></Include>")
	      MENU("Games", "<Include><Category>Game</Category></Include>"),
	      "chess,mines,mines; Games=chess,mines; Sub=mines");
	check(*state, "<Include><All/></Include>", "");
}

static void reads_legacy_directories(void **state)
{
	write_app(*state, "etc/old/Tools/saw.desktop", "");
	write_app(*state, "etc/old/Tools/known.desktop", "Game;");
	write_file(*state, "etc/old/Tools/.directory", "[Desktop Entry]\nType=Directory\nName=Toolbox\n");
	check(*state, "<LegacyDir prefix='old-'>old</LegacyDir>", "old-saw; Toolbox=old-saw");
	check(*state, "<LegacyDir>old</LegacyDir>" MENU("Tools", "<Include><Category>Legacy</Category></Include>"),
	      "saw; Toolbox=saw");
	check(*state, "<LegacyDir>missing</LegacyDir>", "");
}

static void write_description(const char *directory, const char *file, const char *text)
{
	g_autofree char *path = g_strconcat("directories/", file, NULL);
	g_autofree char *content = g_strconcat("[Desktop Entry]\nType=Directory\n", text, NULL);
	write_file(directory, path, content);
}

#define GAMES(extra) \
	DIRS "<Include><All/></Include>" MENU("G", extra "<Include><Category>Game</Category></Include>")

static void reads_directory_files(void **state)
{
	write_description(*state, "a.directory", "Name=Play\n");
	check(*state, GAMES("<Directory>a.directory</Directory>"), "chess,kde-plain,mines,web; Play=chess,mines");
	/* The last one that exists and is valid. */
	write_description(*state, "bad.directory", "Icon=x\n");
	check(*state, GAMES("<Directory>a.directory</Directory><Directory>bad.directory</Directory>"
	                    "<Directory>missing.directory</Directory>"),
	      "chess,kde-plain,mines,web; Play=chess,mines");
	check(*state, GAMES("<Directory>missing.directory</Directory>"), "chess,kde-plain,mines,web; G=chess,mines");
	write_description(*state, "a.directory", "Name=Play\nNoDisplay=true\n");
	check(*state, GAMES("<Directory>a.directory</Directory>"), "chess,kde-plain,mines,web");
	write_description(*state, "a.directory", "Name=Play\nOnlyShowIn=GNOME;\n");
	check(*state, GAMES("<Directory>a.directory</Directory>"), "chess,kde-plain,mines,web");
}

static void check_layout(const char *directory, const char *layout, const char *expected)
{
	const char *include = "<Include><All/></Include></Menu>";
	g_autofree char *content = g_strconcat("<DefaultAppDirs/>", layout, "<Menu><Name>C</Name>", include,
		"<Menu><Name>A</Name>", include, "<Menu><Name>B</Name>", include, "<Menu><Name>D</Name>", include, NULL);
	g_autofree char *text = g_strdup_printf("<Menu><Name>R</Name>%s</Menu>", content);

	write_file(directory, "etc/applications.menu", text);
	g_autofree char *built = build(directory);
	g_autoptr(GString) order = g_string_new(NULL);
	for (const char *p = strstr(built, "; "); p != NULL; p = strstr(p + 2, "; "))
		g_string_append_c(order, p[2]);
	assert_string_equal(order->str, expected);
}

static void follows_layouts(void **state)
{
	check_layout(*state, "", "ABCD");
	check_layout(*state, "<Layout><Menuname>C</Menuname><Merge type='menus'/></Layout>", "CABD");
	check_layout(*state, "<Layout><Merge type='files'/><Merge type='menus'/><Menuname>B</Menuname>"
	             "<Menuname>A</Menuname></Layout>", "CDBA");
	check_layout(*state, "<Layout><Menuname>D</Menuname><Merge type='all'/><Menuname>A</Menuname>"
	             "<Menuname>missing</Menuname></Layout>", "DBCA");
	check_layout(*state, "<Layout><Menuname>D</Menuname><Menuname>D</Menuname></Layout>", "DABC");
	check_layout(*state, "<Layout/><DefaultLayout><Menuname>B</Menuname><Merge type='all'/></DefaultLayout>",
	             "BACD");
}

static void fills_the_virtual_menu(void **state)
{
	g_autofree char *plain = build(*state);
	assert_string_equal(plain, "chess,kde-plain,mines,web; Games=chess,mines; Network=chess,web");

	write_file(*state, "etc/applications-merged/a.menu",
	           "<Menu><Name>Applications</Name>" MENU("Rest", "<OnlyUnallocated/><Include><All/></Include>")
	           MENU("Network", "<Exclude><Category>Game</Category></Exclude>") "</Menu>");
	g_autofree char *merged = build(*state);
	assert_string_equal(merged, "chess,kde-plain,mines,web; Games=chess,mines; Network=web; Rest=kde-plain");
}

int main(void)
{
	setlocale(LC_ALL, "C.UTF-8");
	g_unsetenv("XDG_CURRENT_DESKTOP");

	const struct CMUnitTest tests[] = {
		cmocka_unit_test_setup_teardown(applies_matching_rules, make_apps, remove_directory),
		cmocka_unit_test_setup_teardown(applies_rules_in_order, make_apps, remove_directory),
		cmocka_unit_test_setup_teardown(finds_unallocated_applications, make_apps, remove_directory),
		cmocka_unit_test_setup_teardown(nests_menus, make_apps, remove_directory),
		cmocka_unit_test_setup_teardown(overrides_applications, make_apps, remove_directory),
		cmocka_unit_test_setup_teardown(reads_legacy_directories, make_apps, remove_directory),
		cmocka_unit_test_setup_teardown(reads_directory_files, make_apps, remove_directory),
		cmocka_unit_test_setup_teardown(follows_layouts, make_apps, remove_directory),
		cmocka_unit_test_setup_teardown(fills_the_virtual_menu, make_apps, remove_directory),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
