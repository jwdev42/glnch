/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/parse_desktop.h"

#include "support.h"

#include <sys/stat.h>

static const char minimal[] = "[Desktop Entry]\nType=Application\nName=A\nExec=sh\n";

static ParseResult parse(const char *path, DesktopEntry **entry)
{
	g_autoptr(GError) error = NULL;
	ParseResult result = parse_desktop_file(path, "a.desktop", SCOPE_USER, ORIGIN_NATIVE, entry, &error);

	/* The outputs must agree with the result, whatever the input is. */
	assert_int_equal(result == PARSE_VISIBLE, *entry != NULL);
	assert_int_equal(result == PARSE_FAILED, error != NULL);
	return result;
}

static ParseResult parse_bytes(const char *directory, const char *bytes, gssize length)
{
	g_autofree char *path = g_build_filename(directory, "a.desktop", NULL);
	g_autoptr(DesktopEntry) entry = NULL;

	assert_true(g_file_set_contents(path, bytes, length, NULL));
	return parse(path, &entry);
}

static ParseResult parse_with(const char *directory, const char *extra)
{
	g_autofree char *text = g_strconcat(minimal, extra, NULL);
	return parse_bytes(directory, text, -1);
}

static void reads_all_fields(void **state)
{
	g_autoptr(DesktopEntry) entry = NULL;
	(void)state;

	assert_int_equal(parse(TEST_DATA_DIR "/full.desktop", &entry), PARSE_VISIBLE);
	assert_string_equal(desktop_entry_get_id(entry), "a.desktop");
	assert_string_equal(desktop_entry_get_name(entry), "Dateien prüfen");
	assert_string_equal(desktop_entry_get_generic_name(entry), "File Manager");
	assert_string_equal(desktop_entry_get_comment(entry), "Browse files");
	assert_string_equal(desktop_entry_get_icon(entry), "folder");
	assert_string_equal(desktop_entry_get_keywords(entry)[1], "manager");
	assert_null(desktop_entry_get_keywords(entry)[2]);
	assert_true(desktop_entry_get_terminal(entry));
	assert_int_equal(desktop_entry_get_scope(entry), SCOPE_USER);
	assert_int_equal(desktop_entry_get_origin(entry), ORIGIN_FLATPAK);

	const char *expected[] = { "Utility", "System", NULL };
	assert_int_equal(desktop_entry_get_categories(entry), category_mask_from_names(expected));
}

static void masks_entries(void **state)
{
	const char *directory = *state;

	g_unsetenv("XDG_CURRENT_DESKTOP");
	assert_int_equal(parse_with(directory, ""), PARSE_VISIBLE);
	assert_int_equal(parse_bytes(directory, "[Desktop Entry]\nHidden=true\n", -1), PARSE_MASKED);
	assert_int_equal(parse_with(directory, "NoDisplay=true\n"), PARSE_MASKED);
	assert_int_equal(parse_with(directory, "NoDisplay=nonsense\n"), PARSE_VISIBLE);
	assert_int_equal(parse_with(directory, "TryExec=/does/not/exist\n"), PARSE_MASKED);
	assert_int_equal(parse_with(directory, "TryExec=sh\n"), PARSE_VISIBLE);
	assert_int_equal(parse_with(directory, "Exec=glnch-no-such-program\n"), PARSE_MASKED);
	assert_int_equal(parse_with(directory, "Type=Link\n"), PARSE_MASKED);
}

static void honours_current_desktop(void **state)
{
	const char *directory = *state;

	g_unsetenv("XDG_CURRENT_DESKTOP");
	assert_int_equal(parse_with(directory, "OnlyShowIn=GNOME;\n"), PARSE_MASKED);
	assert_int_equal(parse_with(directory, "NotShowIn=GNOME;\n"), PARSE_VISIBLE);
	g_setenv("XDG_CURRENT_DESKTOP", "sway:wlroots", TRUE);
	assert_int_equal(parse_with(directory, "OnlyShowIn=GNOME;wlroots;\n"), PARSE_VISIBLE);
	assert_int_equal(parse_with(directory, "NotShowIn=wlroots;\n"), PARSE_MASKED);
	assert_int_equal(parse_with(directory, "OnlyShowIn=GNOME;\n"), PARSE_MASKED);
	g_unsetenv("XDG_CURRENT_DESKTOP");
}

static void rejects_malformed_files(void **state)
{
	const char *directory = *state;
	static const char binary[] = "\x7f" "ELF\0\0\xff\xfe\n[[[=\n";

	assert_int_equal(parse_bytes(directory, "", -1), PARSE_FAILED);
	assert_int_equal(parse_bytes(directory, "[Desktop Ent", -1), PARSE_FAILED);
	assert_int_equal(parse_bytes(directory, "[Other]\nName=A\n", -1), PARSE_FAILED);
	assert_int_equal(parse_bytes(directory, binary, sizeof(binary)), PARSE_FAILED);
	assert_int_equal(parse_bytes(directory, "[Desktop Entry]\nName=A\nExec=sh\n", -1), PARSE_FAILED);
	assert_int_equal(parse_bytes(directory, "[Desktop Entry]\nType=Application\nExec=sh\n", -1), PARSE_FAILED);
	assert_int_equal(parse_bytes(directory, "[Desktop Entry]\nType=Application\nName=A\n", -1), PARSE_FAILED);
	assert_int_equal(parse_with(directory, "Name=  \n"), PARSE_FAILED);
	assert_int_equal(parse_with(directory, "Name=\xff\xfe\n"), PARSE_FAILED);
	assert_int_equal(parse_with(directory, "Exec=\n"), PARSE_FAILED);
	assert_int_equal(parse_with(directory, "Exec=sh 'open quote\n"), PARSE_FAILED);

	/* Cutting a valid file anywhere must never crash. */
	for (size_t n = 0; n < sizeof(minimal); n++)
		parse_bytes(directory, minimal, (gssize)n);
}

static void tolerates_bad_optional_text(void **state)
{
	assert_int_equal(parse_with(*state, "Comment=\xff\nIcon=\\q\nKeywords=\xfe;\n"), PARSE_VISIBLE);
}

static void flattens_line_breaks(void **state)
{
	g_autofree char *path = g_build_filename(*state, "a.desktop", NULL);
	g_autoptr(DesktopEntry) entry = NULL;

	assert_true(g_file_set_contents(path, "[Desktop Entry]\nType=Application\nExec=sh\nName=A\\nB\n", -1, NULL));
	assert_int_equal(parse(path, &entry), PARSE_VISIBLE);
	assert_string_equal(desktop_entry_get_name(entry), "A B");
}

static void accepts_dbus_activation_without_exec(void **state)
{
	assert_int_equal(parse_bytes(*state, "[Desktop Entry]\nType=Application\nName=A\nDBusActivatable=true\n", -1),
	                 PARSE_VISIBLE);
}

static void rejects_special_files(void **state)
{
	const char *directory = *state;
	g_autoptr(DesktopEntry) entry = NULL;
	g_autofree char *fifo = g_build_filename(directory, "fifo.desktop", NULL);
	g_autofree char *missing = g_build_filename(directory, "missing.desktop", NULL);
	g_autofree char *huge = g_strnfill(1024 * 1024 + 1, '#');

	assert_int_equal(mkfifo(fifo, 0600), 0);
	assert_int_equal(parse(fifo, &entry), PARSE_FAILED);
	assert_int_equal(parse(missing, &entry), PARSE_FAILED);
	assert_int_equal(parse(directory, &entry), PARSE_FAILED);
	assert_int_equal(parse_bytes(directory, huge, -1), PARSE_FAILED);
}

int main(void)
{
	/* GLib picks translations by $LANGUAGE, even if the locale is not installed. */
	g_setenv("LC_ALL", "C.UTF-8", TRUE);
	g_setenv("LANGUAGE", "de", TRUE);

	const struct CMUnitTest tests[] = {
		cmocka_unit_test(reads_all_fields),
		cmocka_unit_test_setup_teardown(masks_entries, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(honours_current_desktop, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(rejects_malformed_files, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(tolerates_bad_optional_text, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(flattens_line_breaks, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(accepts_dbus_activation_without_exec, make_directory,
		                                remove_directory),
		cmocka_unit_test_setup_teardown(rejects_special_files, make_directory, remove_directory),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
