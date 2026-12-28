/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/menu_merge.h"

#include "support.h"

#include <unistd.h>

/* Tests look at the names of menus and at one rule per file. */
static void render(const MenuNode *node, GString *text)
{
	for (size_t i = 0; i < menu_node_count(node); i++) {
		const MenuNode *child = menu_node_child(node, i);
		if (child->type == NODE_MENU) {
			g_string_append_printf(text, "%s[", child->text);
			render(child, text);
			g_string_append(text, "]");
		} else if (child->type == NODE_INCLUDE && menu_node_count(child) > 0) {
			g_string_append_printf(text, "%s ", menu_node_child(child, 0)->text);
		} else if (child->type == NODE_DIRECTORY) {
			g_string_append_printf(text, "%s ", child->text);
		} else if (child->type == NODE_APP_DIR) {
			g_autofree char *name = g_path_get_basename(child->text);
			g_string_append_printf(text, "@%s ", name);
		}
	}
}

/* "user" has the highest precedence, then "etc", then "low". */
static char *load(const char *directory, const char *prefix)
{
	g_autofree char *user = g_build_filename(directory, "user", NULL);
	g_autofree char *etc = g_build_filename(directory, "etc", NULL);
	g_autofree char *low = g_build_filename(directory, "low", NULL);
	const char *menu_dirs[] = { user, etc, low, NULL };
	const char *app_dirs[] = { "/apps/first", "/apps/second", NULL };
	const char *directory_dirs[] = { NULL };
	const MenuPaths paths = {
		.prefix = prefix, .menu_dirs = menu_dirs, .app_dirs = app_dirs, .directory_dirs = directory_dirs,
	};
	g_autoptr(MenuNode) root = menu_merge_load(&paths);
	GString *text = g_string_new(NULL);

	assert_non_null(root);
	render(root, text);
	return g_strchomp(g_string_free_and_steal(text));
}

static void check(const char *directory, const char *prefix, const char *expected)
{
	g_autofree char *actual = load(directory, prefix);
	assert_string_equal(actual, expected);
}

static void write_menu(const char *directory, const char *file, const char *content)
{
	g_autofree char *text = g_strdup_printf("<Menu><Name>R</Name>%s</Menu>", content);
	write_file(directory, file, text);
}

#define RULE(name) "<Include><Category>" name "</Category></Include>"
#define MENU(name, content) "<Menu><Name>" name "</Name>" content "</Menu>"

static void finds_the_main_file(void **state)
{
	write_menu(*state, "low/applications.menu", RULE("low"));
	check(*state, NULL, "low");
	write_menu(*state, "etc/applications.menu", RULE("etc"));
	check(*state, NULL, "etc");
	write_menu(*state, "etc/kde-applications.menu", RULE("kde"));
	check(*state, "kde-", "kde");
	check(*state, "", "etc");
	write_menu(*state, "user/applications.menu", RULE("user"));
	check(*state, NULL, "user");
	/* A broken or empty file does not hide a usable one. */
	write_file(*state, "user/applications.menu", "<Menu>");
	check(*state, NULL, "etc");
	write_file(*state, "user/applications.menu", "");
	check(*state, NULL, "etc");
}

static void falls_back_to_the_virtual_menu(void **state)
{
	g_autofree char *plain = load(*state, NULL);
	assert_non_null(strstr(plain, "Games[Game ]"));
	assert_non_null(strstr(plain, "Health & Fitness[HealthFitness ]"));
	assert_true(g_str_has_prefix(plain, "@second @first"));

	write_menu(*state, "etc/applications-merged/a.menu", MENU("Extra", RULE("x")) MENU("Games", RULE("y")));
	write_file(*state, "etc/applications-merged/b.menu", "");
	write_file(*state, "etc/applications-merged/c.menu", "broken");
	write_file(*state, "etc/applications-merged/ignored.txt", "broken");
	g_autofree char *merged = load(*state, "kde-");
	assert_non_null(strstr(merged, "Extra[x ]"));
	assert_non_null(strstr(merged, "Games[Game y ]"));
}

static void merges_drop_ins_always(void **state)
{
	write_menu(*state, "user/applications-merged/b.menu", RULE("user-b"));
	write_menu(*state, "user/applications-merged/a.menu", RULE("user-a"));
	write_menu(*state, "etc/applications-merged/z.menu", RULE("etc-z"));
	/* Not asked for: at the end. Those of the user win, so they come last. */
	write_menu(*state, "etc/applications.menu", RULE("main"));
	check(*state, NULL, "main etc-z user-a user-b");
	/* Asked for: at the given position, and only once. */
	write_menu(*state, "etc/applications.menu", "<DefaultMergeDirs/>" RULE("main"));
	check(*state, NULL, "etc-z user-a user-b main");
	/* The prefix applies to the main file only. */
	write_menu(*state, "etc/kde-applications.menu", RULE("kde"));
	check(*state, "kde-", "kde etc-z user-a user-b");
}

static void merges_files(void **state)
{
	write_menu(*state, "etc/applications.menu",
	           RULE("1") "<MergeFile>x/a.menu</MergeFile>" RULE("2") MENU("Sub", "<MergeFile>x/a.menu</MergeFile>"));
	write_menu(*state, "etc/x/a.menu", RULE("a") "<MergeDir>more</MergeDir>");
	write_menu(*state, "etc/x/more/b.menu", RULE("b"));
	check(*state, NULL, "1 a b 2 Sub[a b ]");
	/* Of two references to the same file, the last one counts. */
	write_menu(*state, "etc/applications.menu",
	           "<MergeFile>x/a.menu</MergeFile>" RULE("1") "<MergeFile>x/a.menu</MergeFile>"
	           "<MergeFile>missing.menu</MergeFile>");
	check(*state, NULL, "1 a b");
}

static void merges_the_parent_file(void **state)
{
	write_menu(*state, "user/applications.menu",
	           "<MergeFile type='parent'>/nonsense.menu</MergeFile>" MENU("A", RULE("user")));
	write_menu(*state, "low/applications.menu", MENU("A", RULE("low")) "<MergeFile type='parent'/>");
	check(*state, NULL, "A[low user ]");
}

static void survives_cycles(void **state)
{
	g_autofree char *link = g_build_filename(*state, "etc", "link.menu", NULL);

	write_menu(*state, "etc/applications.menu", RULE("main") "<MergeFile>a.menu</MergeFile>");
	write_menu(*state, "etc/a.menu", RULE("a") "<MergeFile>link.menu</MergeFile>");
	assert_int_equal(symlink("applications.menu", link), 0);
	check(*state, NULL, "main a");

	/* No cycle, but it would load 2^40 files. */
	for (uint32_t i = 0; i < 40; i++) {
		g_autofree char *file = g_strdup_printf("etc/%u.menu", i);
		g_autofree char *content = g_strdup_printf(
			"<Menu><Name>A</Name><MergeFile>%u.menu</MergeFile></Menu>"
			"<Menu><Name>B</Name><MergeFile>%u.menu</MergeFile></Menu>", i + 1, i + 1);
		write_menu(*state, file, content);
	}
	write_menu(*state, "etc/applications.menu", "<MergeFile>0.menu</MergeFile>");
	g_autofree char *text = load(*state, NULL);
	assert_true(g_str_has_prefix(text, "A["));
}

static size_t count_menus(const MenuNode *node)
{
	size_t n = 0;

	for (size_t i = 0; i < menu_node_count(node); i++) {
		if (menu_node_child(node, i)->type == NODE_MENU)
			n += 1 + count_menus(menu_node_child(node, i));
	}
	return n;
}

static void limits_legacy_directories(void **state)
{
	for (uint32_t i = 0; i < 5000; i++) {
		g_autofree char *directory = g_strdup_printf("%s/etc/old/%u", (const char *)*state, i);
		assert_int_equal(g_mkdir_with_parents(directory, 0700), 0);
	}
	write_menu(*state, "etc/applications.menu", "<LegacyDir>old</LegacyDir>" MENU("A", ""));

	g_autofree char *etc = g_build_filename(*state, "etc", NULL);
	const char *menu_dirs[] = { etc, NULL };
	const char *none[] = { NULL };
	const MenuPaths paths = { .menu_dirs = menu_dirs, .app_dirs = none, .directory_dirs = none };
	g_autoptr(MenuNode) root = menu_merge_load(&paths);
	/* The content of "old" itself goes into the root, and "A" is no legacy menu. */
	assert_int_equal(count_menus(root), 4096 - 1 + 1);
}

static void joins_duplicates(void **state)
{
	write_menu(*state, "etc/applications.menu",
	           MENU("A", RULE("1") MENU("X", RULE("2"))) MENU("B", "") MENU("A", MENU("X", RULE("3")) RULE("4")));
	check(*state, NULL, "B[]A[1 X[2 3 ]4 ]");
	write_menu(*state, "etc/applications.menu",
	           "<AppDir>/x</AppDir><AppDir>/y</AppDir><AppDir>/x</AppDir>"
	           "<Directory>a</Directory><Directory>b</Directory><Directory>a</Directory>");
	check(*state, NULL, "@y @x b a");
}

static void check_move(const char *directory, const char *old, const char *new, const char *expected)
{
	g_autofree char *content = g_strdup_printf(
		MENU("A", RULE("a") MENU("X", RULE("x"))) MENU("B", RULE("b"))
		"<Move><Old>%s</Old><New>%s</New></Move>", old, new);
	write_menu(directory, "etc/applications.menu", content);
	check(directory, NULL, expected);
}

static void moves_menus(void **state)
{
	check_move(*state, "A", "C", "B[b ]C[a X[x ]]");
	check_move(*state, "A/X", "X", "A[a ]B[b ]X[x ]");
	check_move(*state, "A/X", "New/Deep/Y", "A[a ]B[b ]New[Deep[Y[x ]]]");
	/* Existing target: the moved content comes first. */
	check_move(*state, "A", "B", "B[a X[x ]b ]");
	check_move(*state, "A/X", "A", "A[x a ]B[b ]");
	/* Impossible or pointless. */
	check_move(*state, "missing", "B", "A[a X[x ]]B[b ]");
	check_move(*state, "A", "A", "A[a X[x ]]B[b ]");
	check_move(*state, "A", "A/X/Y", "A[a X[x ]]B[b ]");
	check_move(*state, "/", "B", "A[a X[x ]]B[b ]");
}

static void deletes_menus(void **state)
{
	write_menu(*state, "etc/applications.menu",
	           MENU("A", "<Deleted/>" MENU("X", "")) MENU("B", "<Deleted/><NotDeleted/>")
	           MENU("C", MENU("D", "<NotDeleted/><Deleted/>")) MENU("E", ""));
	check(*state, NULL, "B[]C[]E[]");
	/* A drop-in can delete a menu, and bring one back. */
	write_menu(*state, "user/applications-merged/a.menu", MENU("E", "<Deleted/>") MENU("A", "<NotDeleted/>"));
	check(*state, NULL, "B[]C[]A[X[]]");
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test_setup_teardown(finds_the_main_file, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(falls_back_to_the_virtual_menu, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(merges_drop_ins_always, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(merges_files, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(merges_the_parent_file, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(survives_cycles, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(limits_legacy_directories, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(joins_duplicates, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(moves_menus, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(deletes_menus, make_directory, remove_directory),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
