/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "view_model/app_list.h"

#include "support.h"

typedef struct {
	AppList *apps;
	/* Owned by the list. */
	AppMenu *games;
	AppMenu *network;
	AppMenu *office;
} Fixture;

static DesktopEntry *add(GPtrArray *entries, const char *name, const char *comment, const char *keyword)
{
	const char *keywords[] = { keyword, NULL };
	DesktopEntry *entry = desktop_entry_new(&(DesktopEntryInfo){
		.id = name, .path = "/nonexistent/a.desktop", .name = name, .comment = comment,
		.keywords = keywords,
	});
	g_ptr_array_add(entries, entry);
	return entry;
}

static AppMenu *add_menu(GPtrArray *menus, const char *name, DesktopEntry *a, DesktopEntry *b)
{
	g_autoptr(GHashTable) entries = g_hash_table_new(NULL, NULL);

	g_hash_table_add(entries, a);
	g_hash_table_add(entries, b);
	AppMenu *menu = app_menu_new(name, 0, entries);
	g_ptr_array_add(menus, menu);
	return menu;
}

static void fill(Fixture *fixture)
{
	g_autoptr(GPtrArray) entries = g_ptr_array_new_with_free_func(g_object_unref);
	g_autoptr(GPtrArray) menus = g_ptr_array_new_with_free_func(g_object_unref);

	DesktopEntry *translator = add(entries, "Übersetzer", "Translate text", "language");
	DesktopEntry *chess = add(entries, "Chess", "Play online", "board");
	DesktopEntry *browser = add(entries, "Browser", "Visit pages", "web");
	DesktopEntry *mines = add(entries, "Mines", NULL, "bomb");
	add(entries, "Plain", "Belongs nowhere", NULL);
	fixture->games = add_menu(menus, "Games", chess, mines);
	fixture->network = add_menu(menus, "Network", chess, browser);
	fixture->office = add_menu(menus, "Office", translator, translator);
	app_list_set_content(fixture->apps, entries, menus);
}

static int set_up(void **state)
{
	Fixture *fixture = g_new0(Fixture, 1);

	fixture->apps = app_list_new();
	fill(fixture);
	*state = fixture;
	return 0;
}

static int tear_down(void **state)
{
	Fixture *fixture = *state;
	g_object_unref(fixture->apps);
	g_free(fixture);
	return 0;
}

static void check_items(AppList *apps, const char *expected)
{
	GListModel *items = app_list_get_items(apps);
	GString *names = g_string_new(NULL);

	for (guint i = 0; i < g_list_model_get_n_items(items); i++) {
		g_autoptr(AppItem) item = g_list_model_get_item(items, i);
		g_string_append_printf(names, "%s%s", i > 0 ? " " : "", app_item_get_name(item));
	}
	g_autofree char *actual = g_string_free_and_steal(names);
	assert_string_equal(actual, expected);
}

static void filters_by_menu(void **state)
{
	const Fixture *fixture = *state;
	AppList *apps = fixture->apps;

	assert_int_equal(g_list_model_get_n_items(app_list_get_menus(apps)), 3);
	app_list_pick_menu(apps, fixture->games, false);
	check_items(apps, "Chess Mines");
	app_list_pick_menu(apps, fixture->network, true);
	check_items(apps, "Browser Chess Mines");
	app_list_set_match_all(apps, true);
	check_items(apps, "Chess");
	app_list_pick_menu(apps, fixture->office, true);
	check_items(apps, "");
	assert_int_equal(app_list_get_state(apps), APP_LIST_NO_MATCH);
	app_list_pick_menu(apps, NULL, false);
	assert_int_equal(g_list_model_get_n_items(app_list_get_items(apps)), 5);
	assert_int_equal(app_list_get_state(apps), APP_LIST_READY);
}

static void count_signal(uint32_t *count)
{
	(*count)++;
}

static void picks_menus(void **state)
{
	const Fixture *fixture = *state;
	AppList *apps = fixture->apps;
	uint32_t n_changes = 0;

	g_signal_connect_swapped(apps, "selection-changed", G_CALLBACK(count_signal), &n_changes);

	/* All applications by default; combining with "all" does nothing. */
	assert_true(app_list_is_selected(apps, NULL));
	app_list_pick_menu(apps, NULL, true);
	app_list_pick_menu(apps, NULL, false);
	assert_true(app_list_is_selected(apps, NULL));
	assert_int_equal(n_changes, 0);

	/* A plain pick replaces the selection, and repeating it changes nothing. */
	app_list_pick_menu(apps, fixture->games, false);
	app_list_pick_menu(apps, fixture->network, false);
	app_list_pick_menu(apps, fixture->network, false);
	assert_true(app_list_is_selected(apps, fixture->network));
	assert_false(app_list_is_selected(apps, fixture->games));
	assert_false(app_list_is_selected(apps, NULL));
	assert_int_equal(n_changes, 2);

	app_list_pick_menu(apps, fixture->games, true);
	app_list_pick_menu(apps, NULL, true);
	assert_true(app_list_is_selected(apps, fixture->network));
	assert_true(app_list_is_selected(apps, fixture->games));
	app_list_pick_menu(apps, fixture->games, false);
	assert_false(app_list_is_selected(apps, fixture->network));

	/* Removing the last one leads back to all applications. */
	app_list_pick_menu(apps, fixture->games, true);
	assert_true(app_list_is_selected(apps, NULL));
	assert_int_equal(g_list_model_get_n_items(app_list_get_items(apps)), 5);
}

static void new_content_resets_the_selection(void **state)
{
	Fixture *fixture = *state;

	app_list_pick_menu(fixture->apps, fixture->games, false);
	fill(fixture);
	assert_true(app_list_is_selected(fixture->apps, NULL));
	assert_int_equal(g_list_model_get_n_items(app_list_get_items(fixture->apps)), 5);
	assert_int_equal(g_list_model_get_n_items(app_list_get_menus(fixture->apps)), 3);
}

static void searches(void **state)
{
	AppList *apps = ((const Fixture *)*state)->apps;

	app_list_set_query(apps, "uber");
	check_items(apps, "Übersetzer");
	app_list_set_query(apps, "BOMB");
	check_items(apps, "Mines");
	app_list_set_query(apps, "  chess   online ");
	check_items(apps, "Chess");
	app_list_set_query(apps, "chess web");
	check_items(apps, "");
	app_list_set_query(apps, " ");
	assert_int_equal(g_list_model_get_n_items(app_list_get_items(apps)), 5);
	/* A name beats a match elsewhere. */
	app_list_set_query(apps, "pla");
	check_items(apps, "Plain Chess");
}

static void combines_search_and_menu(void **state)
{
	AppList *apps = ((const Fixture *)*state)->apps;

	app_list_set_query(apps, "s");
	app_list_pick_menu(apps, ((const Fixture *)*state)->network, false);
	check_items(apps, "Chess Browser"); /* the shorter name rates higher */
	app_list_set_query(apps, "mines");
	check_items(apps, "");
}

static void reports_states(void **state)
{
	g_autoptr(AppList) apps = app_list_new();
	g_autoptr(GPtrArray) none = g_ptr_array_new();
	Fixture fixture = { .apps = apps };
	(void)state;

	assert_int_equal(app_list_get_state(apps), APP_LIST_LOADING);
	/* Typed before discovery has finished. */
	app_list_set_query(apps, "mines");
	assert_int_equal(app_list_get_state(apps), APP_LIST_LOADING);
	fill(&fixture);
	check_items(apps, "Mines");
	app_list_set_content(apps, none, none);
	assert_int_equal(app_list_get_state(apps), APP_LIST_NO_APPS);
}

static void on_finished(AppList *apps, gboolean ok, gpointer user_data)
{
	int32_t *outcome = user_data;
	(void)apps;
	*outcome = ok;
}

static void reports_failed_launch(void **state)
{
	AppList *apps = ((const Fixture *)*state)->apps;
	int32_t outcome = -1;
	g_autoptr(AppItem) item = g_list_model_get_item(app_list_get_items(apps), 0);

	g_signal_connect(apps, "launch-finished", G_CALLBACK(on_finished), &outcome);
	assert_true(app_list_launch(apps, item, NULL));
	assert_false(app_list_launch(apps, item, NULL));
	while (outcome < 0)
		g_main_context_iteration(NULL, TRUE);
	assert_int_equal(outcome, FALSE);
	assert_non_null(app_list_get_error(apps));
	assert_true(app_list_launch(apps, item, NULL));
	for (outcome = -1; outcome < 0;)
		g_main_context_iteration(NULL, TRUE);
}

static void shows_errors_as_valid_text(void **state)
{
	AppList *apps = ((const Fixture *)*state)->apps;
	g_autoptr(GPtrArray) entries = g_ptr_array_new_with_free_func(g_object_unref);
	g_autoptr(GPtrArray) menus = g_ptr_array_new();
	int32_t outcome = -1;

	g_ptr_array_add(entries, desktop_entry_new(&(DesktopEntryInfo){
		.id = "a", .path = "/nonexistent/\xff.desktop", .name = "A",
	}));
	app_list_set_content(apps, entries, menus);
	g_autoptr(AppItem) item = g_list_model_get_item(app_list_get_items(apps), 0);
	g_signal_connect(apps, "launch-finished", G_CALLBACK(on_finished), &outcome);
	assert_true(app_list_launch(apps, item, NULL));
	while (outcome < 0)
		g_main_context_iteration(NULL, TRUE);
	assert_true(g_utf8_validate(app_list_get_error(apps), -1, NULL));
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test_setup_teardown(filters_by_menu, set_up, tear_down),
		cmocka_unit_test_setup_teardown(picks_menus, set_up, tear_down),
		cmocka_unit_test_setup_teardown(new_content_resets_the_selection, set_up, tear_down),
		cmocka_unit_test_setup_teardown(searches, set_up, tear_down),
		cmocka_unit_test_setup_teardown(combines_search_and_menu, set_up, tear_down),
		cmocka_unit_test(reports_states),
		cmocka_unit_test_setup_teardown(reports_failed_launch, set_up, tear_down),
		cmocka_unit_test_setup_teardown(shows_errors_as_valid_text, set_up, tear_down),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
