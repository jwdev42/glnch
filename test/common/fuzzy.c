/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "common/fuzzy.h"

#include "support.h"

static int32_t score(const char *pattern, const char *text)
{
	g_autofree char *p = fuzzy_fold(pattern);
	g_autofree char *t = fuzzy_fold(text);
	return fuzzy_score(p, t);
}

static void folds_case_and_marks(void **state)
{
	(void)state;
	g_autofree char *umlaut = fuzzy_fold("ÜBER Größe");
	g_autofree char *decomposed = fuzzy_fold("U\xcc\x88" "ber");
	g_autofree char *empty = fuzzy_fold("");

	assert_string_equal(umlaut, "uber grosse");
	assert_string_equal(decomposed, "uber");
	assert_string_equal(empty, "");
}

static void survives_invalid_utf8(void **state)
{
	(void)state;
	g_autofree char *folded = fuzzy_fold("a\xff\xc3");

	assert_true(g_utf8_validate(folded, -1, NULL));
	assert_true(score("a", "a\xff\xc3") >= 0);
}

static void matches_subsequences(void **state)
{
	(void)state;
	assert_true(score("ffx", "Firefox") >= 0);
	assert_true(score("uber", "Über") >= 0);
	assert_true(score("x", "Firefoy") == FUZZY_NO_MATCH);
	assert_true(score("xf", "Firefox") == FUZZY_NO_MATCH);
	assert_true(score("firefoxx", "Firefox") == FUZZY_NO_MATCH);
	assert_true(score("a", "") == FUZZY_NO_MATCH);
	assert_int_equal(score("", "Firefox"), 0);
	assert_int_equal(score("", ""), 0);
}

static void ranks_better_matches_higher(void **state)
{
	(void)state;
	/* prefix, word start, consecutive, shorter text */
	assert_true(score("fi", "Files") > score("fi", "Profiles"));
	assert_true(score("ed", "Text Editor") > score("ed", "Shredder"));
	assert_true(score("gimp", "GIMP") > score("gimp", "Go Import"));
	assert_true(score("fire", "Fire") > score("fire", "Fire Department Simulator"));
}

static void bounds_long_input(void **state)
{
	(void)state;
	g_autofree char *text = g_strnfill(100000, 'a');

	assert_true(score("a", text) >= 0);
	assert_true(score(text, text) >= 0);
	/* A match separated by an enormous gap does not count. */
	g_autofree char *scattered = g_strdup_printf("x%.200sy", text);
	assert_int_equal(score("xy", scattered), FUZZY_NO_MATCH);
}

int main(void)
{
	const struct CMUnitTest tests[] = {
		cmocka_unit_test(folds_case_and_marks),
		cmocka_unit_test(survives_invalid_utf8),
		cmocka_unit_test(matches_subsequences),
		cmocka_unit_test(ranks_better_matches_higher),
		cmocka_unit_test(bounds_long_input),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
