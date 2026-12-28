/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "common/xdg_dirs.h"

#include "support.h"

static void check_home(const char *value, const char *expected)
{
	g_autofree char *actual = xdg_dirs_home("XDG_DATA_HOME", value, "/home/me", ".local/share");
	assert_string_equal(actual, expected);
}

static void resolves_single_directories(void **state)
{
	(void)state;
	check_home(NULL, "/home/me/.local/share");
	check_home("", "/home/me/.local/share");
	check_home("relative", "/home/me/.local/share");
	check_home("/data//x/../y/", "/data/y");
}

static void check_list(const char *value, const char *expected, const char *expected_invalid)
{
	g_autofree char *invalid = NULL;
	g_auto(GStrv) list = xdg_dirs_list("XDG_DATA_DIRS", value, "/a:/b", &invalid);
	g_autofree char *actual = g_strjoinv(" ", list);

	assert_string_equal(actual, expected);
	assert_int_equal(g_strcmp0(invalid, expected_invalid), 0);
}

static void resolves_lists(void **state)
{
	(void)state;
	check_list(NULL, "/a /b", NULL);
	check_list("", "/a /b", NULL);
	check_list("::", "/a /b", NULL);
	check_list("/x:/y", "/x /y", NULL);
	check_list(":/x::/y/:/x/", "/x /y", NULL);
	check_list("x:/y:z", "/y", "x");
	check_list("x", "/a /b", "x");
}

static void combines_lists(void **state)
{
	const char *const list[] = { "/a", "/home", "/b", NULL };
	(void)state;

	g_auto(GStrv) all = xdg_dirs_prepend("/home", list);
	g_auto(GStrv) below = xdg_dirs_below((const char *const *)all, "menus");
	g_autofree char *actual = g_strjoinv(" ", below);
	assert_string_equal(actual, "/home/menus /a/menus /b/menus");
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(resolves_single_directories),
		cmocka_unit_test(resolves_lists),
		cmocka_unit_test(combines_lists),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
