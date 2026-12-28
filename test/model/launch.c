/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/launch.h"

#include "support.h"

static void on_done(GObject *source, GAsyncResult *result, gpointer user_data)
{
	GAsyncResult **out = user_data;
	(void)source;
	*out = g_object_ref(result);
}

static bool launch(const char *path, bool terminal, GError **error)
{
	g_autoptr(GAsyncResult) result = NULL;
	g_autoptr(DesktopEntry) entry = desktop_entry_new(&(DesktopEntryInfo){
		.id = "a.desktop", .path = path, .name = "A", .terminal = terminal,
	});

	launch_entry_async(entry, NULL, NULL, on_done, &result);
	while (result == NULL)
		g_main_context_iteration(NULL, TRUE);
	return launch_entry_finish(result, error);
}

/* The launched process is not our child, so wait for what it writes. */
static char *wait_for_file(const char *path)
{
	char *text = NULL;

	for (uint32_t i = 0; i < 500; i++) {
		if (g_file_get_contents(path, &text, NULL, NULL) && *text != '\0')
			return text;
		g_clear_pointer(&text, g_free);
		g_usleep(10000);
	}
	fail_msg("%s was not written", path);
	return NULL;
}

static void quotes_terminal_command(void **state)
{
	g_autoptr(GError) error = NULL;
	(void)state;

	g_autofree char *plain = launch_terminal_exec("kitty", "vim %F", NULL);
	assert_string_equal(plain, "'kitty' -e vim %F");
	g_autofree char *odd = launch_terminal_exec("'my term' --title 50%", "top", NULL);
	assert_string_equal(odd, "'my term' '--title' '50%%' -e top");
	assert_null(launch_terminal_exec("'open", "top", &error));
	assert_non_null(error);
}

/* The stub terminal records its arguments. Its name and options contain
 * everything that needs quoting. */
static void runs_in_terminal(void **state)
{
	const char *directory = *state;
	g_autofree char *stub = g_build_filename(directory, "my term", NULL);
	g_autofree char *output = g_build_filename(directory, "output", NULL);
	g_autofree char *script = g_strdup_printf(
		"#!/bin/sh\nprintf '%%s\\n' \"$@\" > '%s.tmp'\nmv '%s.tmp' '%s'\n", output, output, output);
	g_autofree char *terminal = g_strdup_printf("'%s' --title '50%% $HOME'", stub);
	g_autofree char *app = g_build_filename(directory, "a.desktop", NULL);

	write_file(directory, "my term", script);
	assert_int_equal(g_chmod(stub, 0700), 0);
	write_file(directory, "a.desktop",
	           "[Desktop Entry]\nType=Application\nName=A\nTerminal=true\nExec=sh -c \"a b\" %F\n");
	g_setenv("TERMINAL", terminal, TRUE);

	assert_true(launch(app, true, NULL));
	g_autofree char *arguments = wait_for_file(output);
	assert_string_equal(arguments, "--title\n50% $HOME\n-e\nsh\n-c\na b\n");
}

static void reports_failures(void **state)
{
	const char *directory = *state;
	g_autofree char *app = g_build_filename(directory, "a.desktop", NULL);
	g_autoptr(GError) missing = NULL;
	g_autoptr(GError) bad_terminal = NULL;

	assert_false(launch(app, false, &missing));
	assert_non_null(missing);

	write_file(directory, "a.desktop", "[Desktop Entry]\nType=Application\nName=A\nTerminal=true\nExec=sh\n");
	g_setenv("TERMINAL", "/does/not/exist", TRUE);
	assert_false(launch(app, true, &bad_terminal));
	assert_non_null(bad_terminal);
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(quotes_terminal_command),
		cmocka_unit_test_setup_teardown(runs_in_terminal, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(reports_failures, make_directory, remove_directory),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
