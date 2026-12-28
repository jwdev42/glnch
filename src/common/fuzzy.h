/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <stdint.h>

/* Returned by fuzzy_score() if the pattern does not occur in the text. */
enum { FUZZY_NO_MATCH = -1 };

/*
 * Normalise text for matching: case and diacritics are removed, so "Über"
 * becomes "uber". Invalid UTF-8 is repaired. Free the result with g_free().
 */
char *fuzzy_fold(const char *text);

/*
 * Rate how well `pattern` matches `text` as a subsequence; higher is better.
 * Both must come from fuzzy_fold(). An empty pattern matches with score 0.
 * Only a bounded number of leading characters of each string is considered.
 */
int32_t fuzzy_score(const char *pattern, const char *text);
