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

/* Scan the subdirectories "1", "2" and "missing". Returns sorted "root:id=name",
 * where hidden applications have the name "-". */
static char *scan(const char *directory)
{
	static const char *const names[] = { "1", "2", "missing" };
	g_autoptr(GPtrArray) roots = g_ptr_array_new_with_free_func((GDestroyNotify)data_root_free);

	for (size_t i = 0; i < G_N_ELEMENTS(names); i++) {
		g_autofree char *path = g_build_filename(directory, names[i], NULL);
		g_ptr_array_add(roots, data_root_new(path, SCOPE_GLOBAL, ORIGIN_NATIVE));
	}

	g_autoptr(GPtrArray) tables = discovery_scan(roots);
	g_autoptr(GPtrArray) lines = g_ptr_array_new_null_terminated(0, g_free, TRUE);
	assert_int_equal(tables->len, roots->len);
	for (size_t i = 0; i < tables->len; i++) {
		GHashTableIter iter;
		gpointer id, entry;
		g_hash_table_iter_init(&iter, g_ptr_array_index(tables, i));
		while (g_hash_table_iter_next(&iter, &id, &entry))
			g_ptr_array_add(lines, g_strdup_printf("%s:%s=%s", names[i], (const char *)id,
			                                       entry != NULL ? desktop_entry_get_name(entry) : "-"));
	}
	g_ptr_array_sort_values(lines, compare_strings);
	return lines->len > 0 ? g_strjoinv(" ", (char **)lines->pdata) : g_strdup("");
}

static void keeps_roots_apart(void **state)
{
	write_app(*state, "1/a.desktop", "First");
	write_app(*state, "2/a.desktop", "Second");
	write_app(*state, "2/b.desktop", "Other");
	g_autofree char *found = scan(*state);
	assert_string_equal(found, "1:a.desktop=First 2:a.desktop=Second 2:b.desktop=Other");
}

static void reports_hidden_but_not_broken_files(void **state)
{
	write_file(*state, "1/a.desktop", "[Desktop Entry]\nHidden=true\n");
	write_app(*state, "2/a.desktop", "A");
	write_file(*state, "1/b.desktop", "garbage");
	write_app(*state, "2/b.desktop", "B");
	g_autofree char *found = scan(*state);
	assert_string_equal(found, "1:a.desktop=- 2:a.desktop=A 2:b.desktop=B");
}

static void ids_include_subdirectories(void **state)
{
	write_app(*state, "1/kde/x/a.desktop", "Nested");
	write_app(*state, "1/kde/x-a.desktop", "Other");
	write_app(*state, "1/ignored.txt", "Text");
	g_autofree char *found = scan(*state);
	assert_string_equal(found, "1:kde-x-a.desktop=Other");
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
	assert_string_equal(found, "1:a.desktop=A 1:link.desktop=Linked");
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
	g_auto(GStrv) lines = g_strsplit(found, " ", -1);
	assert_int_equal(g_strv_length(lines), 1000);
}

/* None of these links is a loop by itself, but there are billions of ways
 * through them. */
static void limits_the_number_of_directories(void **state)
{
	enum { N = 14 };

	write_app(*state, "1/a.desktop", "A");
	write_app(*state, "2/b.desktop", "B");
	for (uint32_t i = 0; i < N; i++) {
		g_autofree char *directory = g_strdup_printf("%s/1/%u", (const char *)*state, i);
		assert_int_equal(g_mkdir(directory, 0700), 0);
		for (uint32_t k = 0; k < N; k++) {
			g_autofree char *link = g_strdup_printf("%s/to-%u", directory, k);
			g_autofree char *target = g_strdup_printf("../%u", k);
			assert_int_equal(symlink(target, link), 0);
		}
	}
	g_autofree char *found = scan(*state);
	assert_string_equal(found, "1:a.desktop=A 2:b.desktop=B");
}

static void treats_legacy_directories_differently(void **state)
{
	g_autoptr(GPtrArray) roots = g_ptr_array_new_with_free_func((GDestroyNotify)data_root_free);

	g_ptr_array_add(roots, data_root_new_legacy(*state, "old-", "/home/me"));
	write_app(*state, "a.desktop", "A");
	write_app(*state, "sub/b.desktop", "B");
	g_autoptr(GPtrArray) tables = discovery_scan(roots);
	GHashTable *table = g_ptr_array_index(tables, 0);
	assert_int_equal(g_hash_table_size(table), 1);
	assert_true(desktop_entry_has_category(g_hash_table_lookup(table, "old-a.desktop"), "Legacy"));
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test_setup_teardown(keeps_roots_apart, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(reports_hidden_but_not_broken_files, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(ids_include_subdirectories, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(follows_links_without_looping, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(handles_many_files, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(limits_the_number_of_directories, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(treats_legacy_directories_differently, make_directory,
		                                remove_directory),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
