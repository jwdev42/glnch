/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/menu_parse.h"

#include "support.h"

static MenuNode *parse(const char *directory, const char *text, gssize length, GError **error)
{
	g_autofree char *path = g_build_filename(directory, "a.menu", NULL);

	assert_true(g_file_set_contents(path, text, length, NULL));
	return menu_parse_file(path, error);
}

static void check_fails(const char *directory, const char *text)
{
	g_autoptr(GError) error = NULL;
	g_autoptr(MenuNode) menu = parse(directory, text, -1, &error);

	assert_null(menu);
	assert_non_null(error);
}

static void check_child(const MenuNode *node, size_t index, MenuNodeType type, const char *text)
{
	assert_true(index < menu_node_count(node));
	const MenuNode *child = menu_node_child(node, index);
	assert_int_equal(child->type, type);
	if (g_strcmp0(child->text, text) != 0)
		fail_msg("child %zu is \"%s\" instead of \"%s\"", index, child->text, text);
}

static void reads_all_elements(void **state)
{
	static const char text[] =
		"<?xml version='1.0'?>\n"
		"<!DOCTYPE Menu PUBLIC '-//freedesktop//DTD Menu 1.0//EN'\n"
		" 'http://www.freedesktop.org/standards/menu-spec/menu-1.0.dtd'>\n"
		"<Menu xmlns='http://www.freedesktop.org/standards/menu'><Name>Root</Name>\n"
		"<AppDir> apps </AppDir><AppDir>/abs/./apps/</AppDir><DefaultAppDirs/>\n"
		"<MergeFile>x/b.menu</MergeFile><MergeFile type='parent'>ignored</MergeFile>\n"
		"<LegacyDir prefix='old-'>legacy</LegacyDir><Unknown/><KDELegacyDirs/>\n"
		"<Move><Old>A</Old><New>B/C</New><Old>D</Old><New>E</New></Move>\n"
		"<Menu><Name>B&#252;ro &amp; <![CDATA[<x>]]></Name><Deleted/></Menu>\n"
		"<Include><And><Category>X</Category><Not><Filename>a.desktop</Filename></Not></And><All/></Include>\n"
		"<Layout><Menuname inline='true'>M</Menuname><Separator/><Merge type='files'/><Merge type='menus'/></Layout>\n"
		"</Menu>";
	g_autoptr(GError) error = NULL;
	g_autoptr(MenuNode) menu = parse(*state, text, -1, &error);
	g_autofree char *apps = g_build_filename(*state, "apps", NULL);
	g_autofree char *merged = g_build_filename(*state, "x", "b.menu", NULL);
	g_autofree char *self = g_build_filename(*state, "a.menu", NULL);
	g_autofree char *legacy = g_build_filename(*state, "legacy", NULL);

	assert_null(error);
	assert_non_null(menu);
	assert_int_equal(menu_node_count(menu), 11);
	check_child(menu, 0, NODE_APP_DIR, apps);
	check_child(menu, 1, NODE_APP_DIR, "/abs/apps");
	check_child(menu, 2, NODE_DEFAULT_APP_DIRS, NULL);
	check_child(menu, 3, NODE_MERGE_FILE, merged);
	check_child(menu, 4, NODE_MERGE_PARENT, self);
	check_child(menu, 5, NODE_LEGACY_DIR, legacy);
	assert_string_equal(menu_node_child(menu, 5)->extra, "old-");
	check_child(menu, 6, NODE_MOVE, "A");
	assert_string_equal(menu_node_child(menu, 6)->extra, "B/C");
	check_child(menu, 7, NODE_MOVE, "D");
	check_child(menu, 8, NODE_MENU, "Büro & <x>");
	check_child(menu_node_child(menu, 8), 0, NODE_DELETED, NULL);

	const MenuNode *include = menu_node_child(menu, 9);
	assert_int_equal(include->type, NODE_INCLUDE);
	check_child(include, 0, NODE_RULE_AND, NULL);
	check_child(include, 1, NODE_RULE_ALL, NULL);
	check_child(menu_node_child(include, 0), 0, NODE_RULE_CATEGORY, "X");
	check_child(menu_node_child(menu_node_child(include, 0), 1), 0, NODE_RULE_FILENAME, "a.desktop");

	const MenuNode *layout = menu_node_child(menu, 10);
	assert_int_equal(menu_node_count(layout), 2);
	check_child(layout, 0, NODE_LAYOUT_MENU, "M");
	check_child(layout, 1, NODE_LAYOUT_MERGE, NULL);
}

static void ignores_invalid_elements(void **state)
{
	g_autoptr(MenuNode) menu = parse(*state,
		"<Menu><Menu><Deleted/></Menu><Menu><Name>a/b</Name></Menu><AppDir> </AppDir>"
		"<Include><Category/></Include><Move><New>A</New><Old>B</Old></Move><All/></Menu>", -1, NULL);

	/* Rules count only inside of <Include>. */
	assert_non_null(menu);
	assert_int_equal(menu_node_count(menu), 1);
	check_child(menu, 0, NODE_INCLUDE, NULL);
	assert_int_equal(menu_node_count(menu_node_child(menu, 0)), 0);
}

static void rejects_broken_files(void **state)
{
	g_autoptr(GError) error = NULL;
	static const char whole[] = "<Menu><Name>A</Name><Include><All/></Include></Menu>";

	assert_null(parse(*state, "", 0, &error));
	assert_true(g_error_matches(error, G_MARKUP_ERROR, G_MARKUP_ERROR_EMPTY));
	check_fails(*state, " ");
	check_fails(*state, "text");
	check_fails(*state, "<Other/>");
	check_fails(*state, "<Menu>\xff</Menu>");
	for (size_t n = 1; n < sizeof(whole) - 1; n++) {
		g_autofree char *part = g_strndup(whole, n);
		check_fails(*state, part);
	}
}

static void survives_entity_bombs(void **state)
{
	GString *text = g_string_new("<!DOCTYPE Menu [<!ENTITY e0 'AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA'>");

	for (uint32_t i = 1; i < 30; i++)
		g_string_append_printf(text, "<!ENTITY e%u '&e%u;&e%u;&e%u;&e%u;'>", i, i - 1, i - 1, i - 1, i - 1);
	g_string_append(text, "<!ENTITY file SYSTEM '/etc/passwd'>]><Menu><Menu><Name>A&e29;&file;</Name></Menu></Menu>");

	/* Refusing the file is fine, and so is leaving the entities out. */
	g_autoptr(MenuNode) menu = parse(*state, text->str, -1, NULL);
	if (menu != NULL)
		check_child(menu, 0, NODE_MENU, "A");
	g_string_free(text, TRUE);
}

static void limits_nesting(void **state)
{
	GString *text = g_string_new(NULL);

	for (uint32_t i = 0; i < 200; i++)
		g_string_append(text, "<Menu><Name>A</Name>");
	for (uint32_t i = 0; i < 200; i++)
		g_string_append(text, "</Menu>");
	g_autoptr(MenuNode) menu = parse(*state, text->str, -1, NULL);
	g_string_free(text, TRUE);

	assert_non_null(menu);
	size_t depth = 0;
	for (const MenuNode *p = menu; menu_node_count(p) > 0; p = menu_node_child(p, 0))
		depth++;
	assert_int_equal(depth, MENU_MAX_DEPTH + 1);
}

int main(void)
{
	menu_parse_init();
	const struct CMUnitTest tests[] = {
		cmocka_unit_test_setup_teardown(reads_all_elements, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(ignores_invalid_elements, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(rejects_broken_files, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(survives_entity_bombs, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(limits_nesting, make_directory, remove_directory),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
