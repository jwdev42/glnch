/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "common/fuzzy.h"

#include <glib.h>
#include <stddef.h>
#include <string.h>

/* Bounds keep the quadratic matcher cheap for hostile input. */
enum { MAX_PATTERN = 64, MAX_TEXT = 256 };

enum {
	SCORE_MATCH = 16,
	BONUS_CONSECUTIVE = 12,
	BONUS_WORD_START = 8,
	BONUS_PREFIX = 8,
	PENALTY_GAP_START = 3,
	PENALTY_GAP_EXTEND = 1,
	MAX_LENGTH_PENALTY = 8,
	/* Low enough to never win, high enough to never underflow. */
	UNREACHABLE = INT32_MIN / 2,
};

char *fuzzy_fold(const char *text)
{
	g_return_val_if_fail(text != NULL, NULL);

	g_autofree char *valid = g_utf8_make_valid(text, -1);
	g_autofree char *lower = g_utf8_casefold(valid, -1);
	g_autofree char *decomposed = g_utf8_normalize(lower, -1, G_NORMALIZE_ALL);

	GString *folded = g_string_sized_new(strlen(decomposed));
	for (const char *p = decomposed; *p != '\0'; p = g_utf8_next_char(p)) {
		gunichar c = g_utf8_get_char(p);
		if (!g_unichar_ismark(c))
			g_string_append_unichar(folded, c);
	}
	return g_string_free_and_steal(folded);
}

static size_t decode(const char *text, gunichar *out, size_t max)
{
	size_t n = 0;

	for (const char *p = text; *p != '\0' && n < max; p = g_utf8_next_char(p))
		out[n++] = g_utf8_get_char(p);
	return n;
}

static int32_t position_bonus(const gunichar *text, size_t j)
{
	if (j == 0)
		return BONUS_WORD_START + BONUS_PREFIX;
	return g_unichar_isalnum(text[j - 1]) ? 0 : BONUS_WORD_START;
}

/*
 * Dynamic programming over pattern x text. row[j] is the best score of an
 * alignment whose latest pattern character sits exactly on text[j]. `gapped`
 * carries the best predecessor at least one character back, with an affine gap
 * penalty already applied, which keeps the whole thing O(pattern * text).
 * Alignments whose gaps eat up the whole score are too scattered to count.
 */
int32_t fuzzy_score(const char *pattern, const char *text)
{
	g_return_val_if_fail(pattern != NULL && text != NULL, FUZZY_NO_MATCH);

	gunichar p[MAX_PATTERN], t[MAX_TEXT];
	size_t m = decode(pattern, p, MAX_PATTERN);
	size_t n = decode(text, t, MAX_TEXT);

	if (m == 0)
		return 0;
	if (m > n)
		return FUZZY_NO_MATCH;

	int32_t row[MAX_TEXT];
	for (size_t j = 0; j < n; j++)
		row[j] = t[j] == p[0] ? SCORE_MATCH + position_bonus(t, j) : UNREACHABLE;

	for (size_t i = 1; i < m; i++) {
		int32_t adjacent = UNREACHABLE; /* previous row at j - 1 */
		int32_t gapped = UNREACHABLE;

		for (size_t j = 0; j < n; j++) {
			int32_t previous = row[j];
			int32_t best = MAX(adjacent + BONUS_CONSECUTIVE, gapped);

			row[j] = t[j] == p[i] && best > 0
				? best + SCORE_MATCH + position_bonus(t, j)
				: UNREACHABLE;
			gapped = MAX(gapped - PENALTY_GAP_EXTEND, adjacent - PENALTY_GAP_START);
			gapped = MAX(gapped, UNREACHABLE);
			adjacent = previous;
		}
	}

	int32_t best = UNREACHABLE;
	for (size_t j = 0; j < n; j++)
		best = MAX(best, row[j]);
	if (best <= 0)
		return FUZZY_NO_MATCH;

	/* Among equal matches prefer the text with the least left over. */
	int32_t rest = (int32_t)MIN((n - m + 3) / 4, (size_t)MAX_LENGTH_PENALTY);
	return MAX(best - rest, 0);
}
