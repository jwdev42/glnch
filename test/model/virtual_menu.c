/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/virtual_menu.h"

#include "support.h"

static void has_a_menu_for_each_main_category(void **state)
{
	static const char *const categories[] = {
		"AudioVideo", "Audio", "Video", "Development", "Education", "Game", "Graphics", "HealthFitness",
		"Network", "Office", "Science", "Settings", "System", "Utility",
	};
	g_autoptr(MenuNode) root = virtual_menu_new();
	size_t n = 0;
	(void)state;

	for (size_t i = 0; i < menu_node_count(root); i++) {
		const MenuNode *menu = menu_node_child(root, i);
		if (menu->type != NODE_MENU)
			continue;
		const MenuNode *include = menu_node_last(menu, NODE_INCLUDE);
		assert_non_null(include);
		assert_true(n < G_N_ELEMENTS(categories));
		assert_string_equal(menu_node_child(include, 0)->text, categories[n]);
		n++;
	}
	assert_int_equal(n, G_N_ELEMENTS(categories));
}

int main(void)
{
	const struct CMUnitTest tests[] = { cmocka_unit_test(has_a_menu_for_each_main_category) };
	return cmocka_run_group_tests(tests, NULL, NULL);
}
