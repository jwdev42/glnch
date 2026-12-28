/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/category.h"

#include "support.h"

static void maps_names_to_bits(void **state)
{
	const char *known[] = { "GTK", "Network", "X-Foo", "Game", "Network", "", NULL };
	const char *unknown[] = { "GTK", "game", NULL };
	CategoryMask mask = category_mask_from_names(known);
	(void)state;

	size_t n = 0;
	for (size_t i = 0; i < category_count(); i++) {
		if ((mask & category_bit(i)) == 0)
			continue;
		assert_true(g_str_equal(category_label(i), "Network") || g_str_equal(category_label(i), "Games"));
		n++;
	}
	assert_int_equal(n, 2);
	assert_int_equal(category_mask_from_names(unknown), 0);
	assert_int_equal(category_mask_from_names(NULL), 0);
}

int main(void)
{
	const struct CMUnitTest tests[] = { cmocka_unit_test(maps_names_to_bits) };
	return cmocka_run_group_tests(tests, NULL, NULL);
}
