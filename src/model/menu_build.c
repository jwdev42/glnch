/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/menu_build.h"

#include "common/i18n.h"
#include "model/app_menu.h"
#include "model/discovery.h"
#include "model/parse_desktop.h"

#include <gio/gio.h>
#include <string.h>

/* A menu while it is being filled. */
typedef struct Draft Draft;
struct Draft {
	const MenuNode *node;
	const Draft *parent;
	GPtrArray *children; /* of Draft, owned */

	/* Desktop file ID -> DesktopEntry or NULL. Everything in here is borrowed
	 * from the scanned directories. Shared with the parent if equal. */
	GHashTable *pool;
	GHashTable *entries; /* the applications in this menu */
	char *name;          /* NULL if the menu is hidden */
};

typedef struct {
	const GPtrArray *roots;
	const char *home;
	GPtrArray *all_roots;  /* of DataRoot, borrowed or in `own_roots` */
	GPtrArray *own_roots;  /* of DataRoot, owned */
	GHashTable *positions; /* directory node -> index in `all_roots`, plus one */
	GPtrArray *tables;     /* from discovery_scan(all_roots) */
	GHashTable *allocated; /* set of desktop file IDs */
} Builder;

static void draft_free(Draft *draft)
{
	g_ptr_array_unref(draft->children);
	g_hash_table_unref(draft->pool);
	g_hash_table_unref(draft->entries);
	g_free(draft->name);
	g_free(draft);
}

static bool is_app_dir(const MenuNode *node)
{
	return node->type == NODE_APP_DIR || node->type == NODE_LEGACY_APP_DIR;
}

static bool is_same_root(const DataRoot *root, const MenuNode *node)
{
	bool legacy = node->type == NODE_LEGACY_APP_DIR;

	return g_str_equal(root->path, node->text) && root->legacy == legacy &&
		(!legacy || g_strcmp0(root->prefix, node->extra) == 0);
}

/* Find or add the root for a directory node. Returns its position. */
static size_t register_root(Builder *builder, const MenuNode *node)
{
	for (size_t i = 0; i < builder->all_roots->len; i++) {
		if (is_same_root(g_ptr_array_index(builder->all_roots, i), node))
			return i;
	}

	/* The standard directories are known already, with a better scope. */
	const DataRoot *found = NULL;
	for (size_t i = 0; i < builder->roots->len && found == NULL; i++) {
		if (is_same_root(g_ptr_array_index(builder->roots, i), node))
			found = g_ptr_array_index(builder->roots, i);
	}
	if (found == NULL) {
		DataRoot *root = node->type == NODE_LEGACY_APP_DIR
			? data_root_new_legacy(node->text, node->extra, builder->home)
			: data_root_new_for_path(node->text, builder->home);
		g_ptr_array_add(builder->own_roots, root);
		found = root;
	}
	g_ptr_array_add(builder->all_roots, (gpointer)found);
	return builder->all_roots->len - 1;
}

/* Every directory is read only once, however many menus use it. */
static void collect_roots(Builder *builder, const MenuNode *menu)
{
	for (size_t i = 0; i < menu_node_count(menu); i++) {
		MenuNode *child = menu_node_child(menu, i);
		if (is_app_dir(child))
			g_hash_table_insert(builder->positions, child, GSIZE_TO_POINTER(register_root(builder, child) + 1));
		else if (child->type == NODE_MENU)
			collect_roots(builder, child);
	}
}

/* The applications that a menu can choose from: those of its parent, overridden
 * by its own directories, of which the last takes precedence. */
static GHashTable *create_pool(const Builder *builder, const MenuNode *menu, GHashTable *inherited)
{
	GHashTable *pool = NULL;
	GHashTableIter iter;
	gpointer id, entry;

	for (size_t i = 0; i < menu_node_count(menu); i++) {
		const MenuNode *child = menu_node_child(menu, i);
		if (!is_app_dir(child))
			continue;
		if (pool == NULL) {
			pool = g_hash_table_new(g_str_hash, g_str_equal);
			if (inherited != NULL) {
				g_hash_table_iter_init(&iter, inherited);
				while (g_hash_table_iter_next(&iter, &id, &entry))
					g_hash_table_insert(pool, id, entry);
			}
		}
		size_t position = GPOINTER_TO_SIZE(g_hash_table_lookup(builder->positions, child));
		g_hash_table_iter_init(&iter, g_ptr_array_index(builder->tables, position - 1));
		while (g_hash_table_iter_next(&iter, &id, &entry))
			g_hash_table_insert(pool, id, entry);
	}
	if (pool != NULL)
		return pool;
	return inherited != NULL ? g_hash_table_ref(inherited) : g_hash_table_new(g_str_hash, g_str_equal);
}

static Draft *create_draft(const Builder *builder, const MenuNode *menu, const Draft *parent)
{
	Draft *draft = g_new0(Draft, 1);

	draft->node = menu;
	draft->parent = parent;
	draft->pool = create_pool(builder, menu, parent != NULL ? parent->pool : NULL);
	draft->entries = g_hash_table_new(NULL, NULL);
	draft->children = g_ptr_array_new_with_free_func((GDestroyNotify)draft_free);
	for (size_t i = 0; i < menu_node_count(menu); i++) {
		const MenuNode *child = menu_node_child(menu, i);
		if (child->type == NODE_MENU)
			g_ptr_array_add(draft->children, create_draft(builder, child, draft));
	}
	return draft;
}

/* Whether a file is directly in a directory that is part of an old hierarchy,
 * and has no categories by which other menus could find it. */
static bool matches_legacy(DesktopEntry *entry, const char *directory)
{
	const char *path = desktop_entry_get_path(entry);
	size_t length = strlen(directory);

	return desktop_entry_has_category(entry, "Legacy") && g_str_has_prefix(path, directory) &&
		path[length] == '/' && strchr(path + length + 1, '/') == NULL;
}

static bool matches_any(const MenuNode *rules, DesktopEntry *entry);

static bool matches(const MenuNode *rule, DesktopEntry *entry)
{
	switch (rule->type) {
	case NODE_RULE_FILENAME:
		return g_str_equal(desktop_entry_get_id(entry), rule->text);
	case NODE_RULE_CATEGORY:
		return desktop_entry_has_category(entry, rule->text);
	case NODE_RULE_LEGACY:
		return matches_legacy(entry, rule->text);
	case NODE_RULE_ALL:
		return true;
	case NODE_RULE_AND:
		for (size_t i = 0; i < menu_node_count(rule); i++) {
			if (!matches(menu_node_child(rule, i), entry))
				return false;
		}
		return true;
	case NODE_RULE_OR:
		return matches_any(rule, entry);
	case NODE_RULE_NOT:
		return !matches_any(rule, entry);
	default:
		return false;
	}
}

static bool matches_any(const MenuNode *rules, DesktopEntry *entry)
{
	for (size_t i = 0; i < menu_node_count(rules); i++) {
		if (matches(menu_node_child(rules, i), entry))
			return true;
	}
	return false;
}

static void include(Builder *builder, Draft *draft, const MenuNode *rules, bool only_unallocated)
{
	GHashTableIter iter;
	gpointer id, entry;

	g_hash_table_iter_init(&iter, draft->pool);
	while (g_hash_table_iter_next(&iter, &id, &entry)) {
		if (entry == NULL || (only_unallocated && g_hash_table_contains(builder->allocated, id)))
			continue;
		if (!matches_any(rules, entry))
			continue;
		g_hash_table_add(draft->entries, entry);
		/* Stays allocated, even if a later rule excludes it again. */
		if (!only_unallocated)
			g_hash_table_add(builder->allocated, id);
	}
}

static void exclude(Draft *draft, const MenuNode *rules)
{
	GHashTableIter iter;
	gpointer entry;

	g_hash_table_iter_init(&iter, draft->entries);
	while (g_hash_table_iter_next(&iter, &entry, NULL)) {
		if (matches_any(rules, entry))
			g_hash_table_iter_remove(&iter);
	}
}

/* Fill either the menus for unallocated applications or all others. */
static void apply_rules(Builder *builder, Draft *draft, bool only_unallocated)
{
	const MenuNode *menu = draft->node;

	if (menu_node_flag(menu, NODE_ONLY_UNALLOCATED, NODE_NOT_ONLY_UNALLOCATED) == only_unallocated) {
		for (size_t i = 0; i < menu_node_count(menu); i++) {
			const MenuNode *child = menu_node_child(menu, i);
			if (child->type == NODE_INCLUDE)
				include(builder, draft, child, only_unallocated);
			else if (child->type == NODE_EXCLUDE)
				exclude(draft, child);
		}
	}
	for (size_t i = 0; i < draft->children->len; i++)
		apply_rules(builder, g_ptr_array_index(draft->children, i), only_unallocated);
}

/* Try all directories for a .directory file, those of this menu first. Returns
 * false if there is none. */
static bool read_directory_file(const Draft *draft, const char *file, char **name)
{
	if (!g_str_has_suffix(file, ".directory"))
		return false;

	for (const Draft *p = draft; p != NULL; p = p->parent) {
		for (size_t i = menu_node_count(p->node); i > 0; i--) {
			const MenuNode *child = menu_node_child(p->node, i - 1);
			if (child->type != NODE_DIRECTORY_DIR)
				continue;
			g_autofree char *path = g_build_filename(child->text, file, NULL);
			g_autoptr(GError) error = NULL;
			if (parse_directory_file(path, name, &error) != PARSE_FAILED)
				return true;
			if (!g_error_matches(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND))
				g_warning("Skipping %s: %s", path, error->message);
		}
	}
	return false;
}

/* NULL if the menu must not be shown. */
static char *find_name(const Draft *draft)
{
	const MenuNode *menu = draft->node;
	char *name = NULL;

	for (size_t i = menu_node_count(menu); i > 0; i--) {
		const MenuNode *child = menu_node_child(menu, i - 1);
		if (child->type == NODE_DIRECTORY && read_directory_file(draft, child->text, &name))
			return name;
	}
	return g_strdup(i18n_translate_menu(menu->text));
}

/* Drop hidden and empty menus, and give the rest the content of their submenus. */
static void finish(Draft *draft)
{
	for (size_t i = draft->children->len; i > 0; i--) {
		Draft *child = g_ptr_array_index(draft->children, i - 1);
		GHashTableIter iter;
		gpointer entry;

		finish(child);
		if (g_hash_table_size(child->entries) > 0)
			child->name = find_name(child);
		if (child->name == NULL) {
			g_ptr_array_remove_index(draft->children, (guint)(i - 1));
			continue;
		}
		g_hash_table_iter_init(&iter, child->entries);
		while (g_hash_table_iter_next(&iter, &entry, NULL))
			g_hash_table_add(draft->entries, entry);
	}
}

static gint compare_names(gconstpointer a, gconstpointer b)
{
	const Draft *x = a, *y = b;
	gint order = g_utf8_collate(x->name, y->name);

	return order != 0 ? order : strcmp(x->node->text, y->node->text);
}

/* The menu's own layout, else the default of the closest menu around it. NULL
 * means alphabetical order. */
static const MenuNode *find_layout(const Draft *draft)
{
	const MenuNode *layout = menu_node_last(draft->node, NODE_LAYOUT);

	if (layout != NULL && menu_node_count(layout) > 0)
		return layout;
	for (; draft != NULL; draft = draft->parent) {
		layout = menu_node_last(draft->node, NODE_DEFAULT_LAYOUT);
		if (layout != NULL && menu_node_count(layout) > 0)
			return layout;
	}
	return NULL;
}

/* Bring the submenus into the order in which they are shown. */
static void sort_children(Draft *draft)
{
	const MenuNode *layout = find_layout(draft);
	GPtrArray *children = draft->children;
	size_t n_placed = 0;   /* mentioned in the layout, at the start of the array */
	size_t merge_position = 0;
	bool has_merge = false;

	g_ptr_array_sort_values(children, compare_names);
	for (size_t i = 0; layout != NULL && i < menu_node_count(layout); i++) {
		const MenuNode *item = menu_node_child(layout, i);
		if (item->type == NODE_LAYOUT_MERGE && !has_merge) {
			has_merge = true;
			merge_position = n_placed;
		}
		for (size_t k = n_placed; item->type == NODE_LAYOUT_MENU && k < children->len; k++) {
			Draft *child = g_ptr_array_index(children, k);
			if (!g_str_equal(child->node->text, item->text))
				continue;
			g_ptr_array_insert(children, (gint)n_placed, g_ptr_array_steal_index(children, (guint)k));
			n_placed++;
			break;
		}
	}
	/* Move the menus that belong behind the unmentioned ones to the end. */
	for (size_t i = merge_position; has_merge && i < n_placed; i++)
		g_ptr_array_add(children, g_ptr_array_steal_index(children, (guint)merge_position));

	for (size_t i = 0; i < children->len; i++)
		sort_children(g_ptr_array_index(children, i));
}

static void append_menus(const Draft *draft, uint32_t depth, GPtrArray *menus)
{
	for (size_t i = 0; i < draft->children->len; i++) {
		const Draft *child = g_ptr_array_index(draft->children, i);
		g_ptr_array_add(menus, app_menu_new(child->name, depth, child->entries));
		append_menus(child, depth + 1, menus);
	}
}

GPtrArray *menu_build(const MenuNode *root, const GPtrArray *roots, const char *home,
                      GPtrArray **entries)
{
	g_return_val_if_fail(root != NULL && roots != NULL && home != NULL && entries != NULL, NULL);

	g_autoptr(GPtrArray) all_roots = g_ptr_array_new();
	g_autoptr(GPtrArray) own_roots = g_ptr_array_new_with_free_func((GDestroyNotify)data_root_free);
	g_autoptr(GHashTable) positions = g_hash_table_new(NULL, NULL);
	g_autoptr(GHashTable) allocated = g_hash_table_new(g_str_hash, g_str_equal);
	Builder builder = {
		.roots = roots,
		.home = home,
		.all_roots = all_roots,
		.own_roots = own_roots,
		.positions = positions,
		.allocated = allocated,
	};

	collect_roots(&builder, root);
	g_autoptr(GPtrArray) tables = discovery_scan(all_roots);
	builder.tables = tables;

	Draft *draft = create_draft(&builder, root, NULL);
	apply_rules(&builder, draft, false);
	apply_rules(&builder, draft, true);
	finish(draft);
	sort_children(draft);

	GPtrArray *menus = g_ptr_array_new_with_free_func(g_object_unref);
	append_menus(draft, 0, menus);

	*entries = g_ptr_array_new_with_free_func(g_object_unref);
	GHashTableIter iter;
	gpointer entry;
	g_hash_table_iter_init(&iter, draft->entries);
	while (g_hash_table_iter_next(&iter, &entry, NULL))
		g_ptr_array_add(*entries, g_object_ref(entry));
	draft_free(draft);
	return menus;
}
