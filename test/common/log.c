/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "common/log.h"

#include "support.h"

#include <locale.h>

static void parses_levels(void **state)
{
	GLogLevelFlags level = 0;
	(void)state;

	assert_true(log_parse_level("debug", &level));
	assert_int_equal(level, G_LOG_LEVEL_DEBUG);
	assert_true(log_parse_level("Warning", &level));
	assert_int_equal(level, G_LOG_LEVEL_WARNING);
	assert_false(log_parse_level("", &level));
	assert_false(log_parse_level("warn", &level));
	assert_int_equal(level, G_LOG_LEVEL_WARNING);
}

/* One test, because GLib accepts a log writer only once per process. */
static void writes_filtered_file(void **state)
{
	g_autofree char *path = g_build_filename(*state, "log", NULL);
	g_autofree char *bad_path = g_build_filename(*state, "missing", "log", NULL);
	g_autofree char *text = NULL;
	g_autoptr(GError) error = NULL;

	assert_false(log_init(bad_path, G_LOG_LEVEL_MESSAGE, &error));
	assert_non_null(error);
	assert_true(log_init(path, G_LOG_LEVEL_MESSAGE, NULL));
	g_message("shown grün");
	g_info("dropped");
	assert_true(g_file_get_contents(path, &text, NULL, NULL));
	assert_non_null(strstr(text, "shown grün"));
	assert_null(strstr(text, "dropped"));
}

int main(void)
{
	/* GLib escapes what the locale cannot represent. */
	setlocale(LC_ALL, "C.UTF-8");

	const struct CMUnitTest tests[] = {
		cmocka_unit_test(parses_levels),
		cmocka_unit_test_setup_teardown(writes_filtered_file, make_directory, remove_directory),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
