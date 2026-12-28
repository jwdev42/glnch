/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "view_model/app_list.h"

#include "support.h"

static CategoryMask mask(const char *a, const char *b)
{
	const char *names[] = { a, b, NULL };
	return category_mask_from_names(names);
}

static void add(GPtrArray *entries, const char *name, const char *comment, const char *keyword,
                CategoryMask categories)
{
	const char *keywords[] = { keyword, NULL };
	g_ptr_array_add(entries, desktop_entry_new(&(DesktopEntryInfo){
		.id = name, .path = "/nonexistent/a.desktop", .name = name, .comment = comment,
		.keywords = keywords, .categories = categories,
	}));
}

static GPtrArray *create_entries(void)
{
	GPtrArray *entries = g_ptr_array_new_with_free_func(g_object_unref);

	add(entries, "Übersetzer", "Translate text", "language", mask("Office", NULL));
	add(entries, "Chess", "Play online", "board", mask("Game", "Network"));
	add(entries, "Browser", "Visit pages", "web", mask("Network", NULL));
	add(entries, "Mines", NULL, "bomb", mask("Game", NULL));
	add(entries, "Plain", "Belongs nowhere", NULL, 0);
	return entries;
}

static int set_up(void **state)
{
	g_autoptr(GPtrArray) entries = create_entries();
	AppList *apps = app_list_new();

	app_list_set_entries(apps, entries);
	*state = apps;
	return 0;
}

static int tear_down(void **state)
{
	g_object_unref(*state);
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

static void filters_by_category(void **state)
{
	AppList *apps = *state;

	assert_int_equal(app_list_get_available_categories(apps), mask("Game", "Network") | mask("Office", NULL));
	app_list_set_categories(apps, mask("Game", "Network"));
	check_items(apps, "Browser Chess Mines");
	app_list_set_match_all(apps, true);
	check_items(apps, "Chess");
	app_list_set_categories(apps, mask("Game", NULL));
	check_items(apps, "Chess Mines");
	app_list_set_categories(apps, mask("Office", "Game"));
	check_items(apps, "");
	assert_int_equal(app_list_get_state(apps), APP_LIST_NO_MATCH);
	app_list_set_categories(apps, 0);
	assert_int_equal(g_list_model_get_n_items(app_list_get_items(apps)), 5);
	assert_int_equal(app_list_get_state(apps), APP_LIST_READY);
}

static void count_notification(uint32_t *count)
{
	(*count)++;
}

static void picks_categories(void **state)
{
	AppList *apps = *state;
	const CategoryMask game = mask("Game", NULL);
	const CategoryMask network = mask("Network", NULL);
	uint32_t n_changes = 0;

	g_signal_connect_swapped(apps, "notify::selected-categories", G_CALLBACK(count_notification),
	                         &n_changes);

	/* All applications by default; combining with "all" does nothing. */
	assert_int_equal(app_list_get_categories(apps), 0);
	app_list_pick_category(apps, 0, true);
	assert_int_equal(app_list_get_categories(apps), 0);
	assert_int_equal(n_changes, 0);

	/* A plain pick replaces the selection, and repeating it changes nothing. */
	app_list_pick_category(apps, game, false);
	app_list_pick_category(apps, network, false);
	app_list_pick_category(apps, network, false);
	assert_int_equal(app_list_get_categories(apps), network);
	assert_int_equal(n_changes, 2);

	app_list_pick_category(apps, game, true);
	assert_int_equal(app_list_get_categories(apps), game | network);
	check_items(apps, "Browser Chess Mines");
	app_list_pick_category(apps, 0, true);
	assert_int_equal(app_list_get_categories(apps), game | network);
	app_list_pick_category(apps, game, false);
	assert_int_equal(app_list_get_categories(apps), game);

	/* Removing the last one leads back to all applications. */
	app_list_pick_category(apps, game, true);
	assert_int_equal(app_list_get_categories(apps), 0);
	app_list_pick_category(apps, game, true);
	app_list_pick_category(apps, network, true);
	app_list_pick_category(apps, 0, false);
	assert_int_equal(app_list_get_categories(apps), 0);
	assert_int_equal(g_list_model_get_n_items(app_list_get_items(apps)), 5);
}

static void searches(void **state)
{
	AppList *apps = *state;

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

static void combines_search_and_category(void **state)
{
	AppList *apps = *state;

	app_list_set_query(apps, "s");
	app_list_set_categories(apps, mask("Network", NULL));
	check_items(apps, "Chess Browser"); /* the shorter name rates higher */
	app_list_set_query(apps, "mines");
	check_items(apps, "");
}

static void reports_states(void **state)
{
	g_autoptr(AppList) apps = app_list_new();
	g_autoptr(GPtrArray) none = g_ptr_array_new();
	g_autoptr(GPtrArray) entries = create_entries();
	(void)state;

	assert_int_equal(app_list_get_state(apps), APP_LIST_LOADING);
	/* Typed before discovery has finished. */
	app_list_set_query(apps, "mines");
	assert_int_equal(app_list_get_state(apps), APP_LIST_LOADING);
	app_list_set_entries(apps, entries);
	check_items(apps, "Mines");
	app_list_set_entries(apps, none);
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
	AppList *apps = *state;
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

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test_setup_teardown(filters_by_category, set_up, tear_down),
		cmocka_unit_test_setup_teardown(picks_categories, set_up, tear_down),
		cmocka_unit_test_setup_teardown(searches, set_up, tear_down),
		cmocka_unit_test_setup_teardown(combines_search_and_category, set_up, tear_down),
		cmocka_unit_test(reports_states),
		cmocka_unit_test_setup_teardown(reports_failed_launch, set_up, tear_down),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
