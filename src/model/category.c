/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/category.h"

#include <glib.h>

static const struct {
	const char *name; /* as registered in the desktop menu specification */
	const char *label;
} main_categories[] = {
	{ "AudioVideo", "Multimedia" },
	{ "Audio", "Audio" },
	{ "Video", "Video" },
	{ "Development", "Development" },
	{ "Education", "Education" },
	{ "Game", "Games" },
	{ "Graphics", "Graphics" },
	{ "Network", "Network" },
	{ "Office", "Office" },
	{ "Science", "Science" },
	{ "Settings", "Settings" },
	{ "System", "System" },
	{ "Utility", "Utilities" },
};

G_STATIC_ASSERT(G_N_ELEMENTS(main_categories) <= 32);

size_t category_count(void)
{
	return G_N_ELEMENTS(main_categories);
}

CategoryMask category_bit(size_t index)
{
	g_return_val_if_fail(index < category_count(), 0);
	return UINT32_C(1) << index;
}

const char *category_label(size_t index)
{
	g_return_val_if_fail(index < category_count(), NULL);
	return main_categories[index].label;
}

CategoryMask category_mask_from_names(const char *const *names)
{
	CategoryMask mask = 0;

	for (; names != NULL && *names != NULL; names++) {
		for (size_t i = 0; i < category_count(); i++) {
			if (g_str_equal(*names, main_categories[i].name))
				mask |= category_bit(i);
		}
	}
	return mask;
}
