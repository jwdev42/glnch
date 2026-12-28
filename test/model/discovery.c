/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/discovery.h"

#include "support.h"

#include <unistd.h>

static void write_app(const char *directory, const char *file, const char *name)
{
	g_autofree char *text = g_strdup_printf("[Desktop Entry]\nType=Application\nExec=sh\nName=%s\n", name);
	write_file(directory, file, text);
}

static gint compare_strings(gconstpointer a, gconstpointer b)
{
	return strcmp(a, b);
}

/* Scan the subdirectories "1", "2" and "missing"; returns sorted "id=name". */
static char *scan(const char *directory)
{
	static const char *const names[] = { "1", "2", "missing" };
	g_autoptr(GPtrArray) roots = g_ptr_array_new_with_free_func((GDestroyNotify)data_root_free);

	for (size_t i = 0; i < G_N_ELEMENTS(names); i++) {
		g_autofree char *path = g_build_filename(directory, names[i], NULL);
		g_ptr_array_add(roots, data_root_new(path, SCOPE_GLOBAL, ORIGIN_NATIVE));
	}

	g_autoptr(GPtrArray) entries = discovery_scan(roots);
	g_autoptr(GPtrArray) lines = g_ptr_array_new_null_terminated(0, g_free, TRUE);
	for (size_t i = 0; i < entries->len; i++) {
		DesktopEntry *entry = g_ptr_array_index(entries, i);
		g_ptr_array_add(lines, g_strdup_printf("%s=%s", desktop_entry_get_id(entry),
		                                       desktop_entry_get_name(entry)));
	}
	g_ptr_array_sort_values(lines, compare_strings);
	return lines->len > 0 ? g_strjoinv(" ", (char **)lines->pdata) : g_strdup("");
}

static void first_root_wins(void **state)
{
	write_app(*state, "1/a.desktop", "First");
	write_app(*state, "2/a.desktop", "Second");
	write_app(*state, "2/b.desktop", "Other");
	g_autofree char *found = scan(*state);
	assert_string_equal(found, "a.desktop=First b.desktop=Other");
}

static void hidden_masks_but_broken_does_not(void **state)
{
	write_file(*state, "1/a.desktop", "[Desktop Entry]\nHidden=true\n");
	write_app(*state, "2/a.desktop", "A");
	write_file(*state, "1/b.desktop", "garbage");
	write_app(*state, "2/b.desktop", "B");
	g_autofree char *found = scan(*state);
	assert_string_equal(found, "b.desktop=B");
}

static void ids_include_subdirectories(void **state)
{
	write_app(*state, "1/kde/x/a.desktop", "Nested");
	write_app(*state, "2/kde-x-a.desktop", "Flat");
	write_app(*state, "1/ignored.txt", "Text");
	g_autofree char *found = scan(*state);
	assert_string_equal(found, "kde-x-a.desktop=Nested");
}

static void follows_links_without_looping(void **state)
{
	g_autofree char *loop = g_build_filename(*state, "1", "loop", NULL);
	g_autofree char *link = g_build_filename(*state, "1", "link.desktop", NULL);
	g_autofree char *dangling = g_build_filename(*state, "1", "gone.desktop", NULL);

	write_app(*state, "1/a.desktop", "A");
	write_app(*state, "store/app", "Linked");
	assert_int_equal(symlink(".", loop), 0);
	assert_int_equal(symlink("../store/app", link), 0);
	assert_int_equal(symlink("../store/gone", dangling), 0);
	g_autofree char *found = scan(*state);
	assert_string_equal(found, "a.desktop=A link.desktop=Linked");
}

static void handles_many_files(void **state)
{
	for (uint32_t i = 0; i < 500; i++) {
		g_autofree char *first = g_strdup_printf("1/%u.desktop", i);
		g_autofree char *second = g_strdup_printf("2/%u.desktop", i);
		write_app(*state, first, "First");
		write_app(*state, second, "Second");
	}
	g_autofree char *found = scan(*state);
	assert_null(strstr(found, "Second"));
	g_auto(GStrv) lines = g_strsplit(found, " ", -1);
	assert_int_equal(g_strv_length(lines), 500);
}

static void on_done(GObject *source, GAsyncResult *result, gpointer user_data)
{
	GAsyncResult **out = user_data;
	(void)source;
	*out = g_object_ref(result);
}

static void async_run_reports_problem_and_entries(void **state)
{
	g_autoptr(GAsyncResult) result = NULL;
	g_autoptr(GError) problem = NULL;

	write_app(*state, "applications/a.desktop", "A");
	g_setenv("XDG_DATA_HOME", *state, TRUE);
	g_setenv("XDG_DATA_DIRS", "", TRUE);
	discovery_run_async(NULL, on_done, &result);
	while (result == NULL)
		g_main_context_iteration(NULL, TRUE);

	g_autoptr(GPtrArray) entries = discovery_run_finish(result, &problem);
	assert_non_null(problem);
	assert_non_null(entries);
	assert_int_equal(entries->len, 1);
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test_setup_teardown(first_root_wins, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(hidden_masks_but_broken_does_not, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(ids_include_subdirectories, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(follows_links_without_looping, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(handles_many_files, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(async_run_reports_problem_and_entries, make_directory,
		                                remove_directory),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
