/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "view_model/app_item.h"

#include "common/fuzzy.h"

#include <string.h>

/* What a match is worth, depending on where it was found. */
enum { WEIGHT_NAME = 4, WEIGHT_KEYWORD = 2, SCORE_COMMENT = 1 };

struct _AppItem {
	GObject parent_instance;

	DesktopEntry *entry;
	GIcon *icon;
	char *collation_key;

	/* Folded once, because they are matched on every key press. */
	char *folded_name;
	char *folded_comment;
	GPtrArray *folded_keywords; /* includes the generic name */

	int32_t score; /* FUZZY_NO_MATCH if filtered out */
};

G_DEFINE_FINAL_TYPE(AppItem, app_item, G_TYPE_OBJECT)

static void app_item_finalize(GObject *object)
{
	AppItem *self = APP_ITEM(object);

	g_clear_object(&self->entry);
	g_clear_object(&self->icon);
	g_free(self->collation_key);
	g_free(self->folded_name);
	g_free(self->folded_comment);
	g_clear_pointer(&self->folded_keywords, g_ptr_array_unref);
	G_OBJECT_CLASS(app_item_parent_class)->finalize(object);
}

static void app_item_class_init(AppItemClass *klass)
{
	G_OBJECT_CLASS(klass)->finalize = app_item_finalize;
}

static void app_item_init(AppItem *self)
{
	self->folded_keywords = g_ptr_array_new_with_free_func(g_free);
}

static GIcon *create_icon(const char *name)
{
	if (name != NULL && g_path_is_absolute(name)) {
		if (g_file_test(name, G_FILE_TEST_IS_REGULAR)) {
			g_autoptr(GFile) file = g_file_new_for_path(name);
			return g_file_icon_new(file);
		}
		return NULL;
	}
	if (name == NULL)
		return NULL;

	/* Themed names must not have an extension, but some files include one. */
	g_autofree char *stem = g_strdup(name);
	char *dot = strrchr(stem, '.');
	if (dot != NULL && (g_str_equal(dot, ".png") || g_str_equal(dot, ".svg") || g_str_equal(dot, ".xpm")))
		*dot = '\0';

	return g_themed_icon_new(stem);
}

AppItem *app_item_new(DesktopEntry *entry)
{
	g_return_val_if_fail(DESKTOP_IS_ENTRY(entry), NULL);

	AppItem *self = g_object_new(APP_TYPE_ITEM, NULL);
	const char *name = desktop_entry_get_name(entry);
	const char *generic_name = desktop_entry_get_generic_name(entry);
	const char *comment = desktop_entry_get_comment(entry);

	self->entry = g_object_ref(entry);
	self->icon = create_icon(desktop_entry_get_icon(entry));
	self->collation_key = g_utf8_collate_key(name, -1);
	self->folded_name = fuzzy_fold(name);
	self->folded_comment = fuzzy_fold(comment != NULL ? comment : "");
	if (generic_name != NULL)
		g_ptr_array_add(self->folded_keywords, fuzzy_fold(generic_name));
	for (const char *const *p = desktop_entry_get_keywords(entry); *p != NULL; p++)
		g_ptr_array_add(self->folded_keywords, fuzzy_fold(*p));
	return self;
}

DesktopEntry *app_item_get_entry(AppItem *self)
{
	return self->entry;
}

const char *app_item_get_name(AppItem *self)
{
	return desktop_entry_get_name(self->entry);
}

const char *app_item_get_description(AppItem *self)
{
	const char *comment = desktop_entry_get_comment(self->entry);
	return comment != NULL ? comment : desktop_entry_get_generic_name(self->entry);
}

GIcon *app_item_get_icon(AppItem *self)
{
	return self->icon;
}

CategoryMask app_item_get_categories(AppItem *self)
{
	return desktop_entry_get_categories(self->entry);
}

bool app_item_is_user(AppItem *self)
{
	return desktop_entry_get_scope(self->entry) == SCOPE_USER;
}

bool app_item_is_flatpak(AppItem *self)
{
	return desktop_entry_get_origin(self->entry) == ORIGIN_FLATPAK;
}

static int32_t score_word(const AppItem *self, const char *word)
{
	int32_t best = FUZZY_NO_MATCH;
	int32_t score = fuzzy_score(word, self->folded_name);

	if (score != FUZZY_NO_MATCH)
		best = score * WEIGHT_NAME;
	for (size_t i = 0; i < self->folded_keywords->len; i++) {
		score = fuzzy_score(word, g_ptr_array_index(self->folded_keywords, i));
		if (score != FUZZY_NO_MATCH)
			best = MAX(best, score * WEIGHT_KEYWORD);
	}
	/* Nearly every word is a subsequence of a whole sentence, so comments
	 * have to contain it literally. */
	if (best == FUZZY_NO_MATCH && strstr(self->folded_comment, word) != NULL)
		best = SCORE_COMMENT;
	return best;
}

void app_item_update_score(AppItem *self, const char *const *words)
{
	g_return_if_fail(APP_IS_ITEM(self) && words != NULL);

	int32_t total = 0;
	for (; *words != NULL; words++) {
		int32_t score = score_word(self, *words);
		if (score == FUZZY_NO_MATCH) {
			total = FUZZY_NO_MATCH;
			break;
		}
		total = MIN(total, INT32_MAX - score) + score;
	}
	self->score = total;
}

bool app_item_matches(AppItem *self)
{
	return self->score != FUZZY_NO_MATCH;
}

gint app_item_compare(gconstpointer a, gconstpointer b, gpointer user_data)
{
	const AppItem *x = a, *y = b;
	(void)user_data;

	if (x->score != y->score)
		return x->score > y->score ? -1 : 1;
	gint order = strcmp(x->collation_key, y->collation_key);
	if (order != 0)
		return order;
	return strcmp(desktop_entry_get_id(x->entry), desktop_entry_get_id(y->entry));
}
