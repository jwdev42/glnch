/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/menu_merge.h"

#include "model/menu_parse.h"
#include "model/virtual_menu.h"

#include <gio/gio.h>
#include <stdlib.h>
#include <string.h>

/* Far more than any real menu has. Files that include each other in several
 * places would otherwise multiply without end. */
enum { MAX_FILES = 256 };

/* The same for old hierarchies, as <LegacyDir> could name any directory. */
enum { MAX_LEGACY_DIRS = 4096 };

/* The files being merged into each other, used to detect cycles. */
typedef struct OpenFile OpenFile;
struct OpenFile {
	const OpenFile *parent;
	const char *path;
};

typedef struct {
	const MenuPaths *paths;
	uint32_t n_files;
	uint32_t n_legacy_dirs;
} Loader;

static void resolve_merges(Loader *loader, MenuNode *menu, const OpenFile *file, uint32_t depth);

static bool is_open(const OpenFile *file, const char *path)
{
	for (; file != NULL; file = file->parent) {
		if (g_str_equal(file->path, path))
			return true;
	}
	return false;
}

/* Some tools leave empty files behind on purpose, which is nothing to warn about. */
static void log_skipped(const char *path, const GError *error)
{
	if (g_error_matches(error, G_MARKUP_ERROR, G_MARKUP_ERROR_EMPTY) ||
	    g_error_matches(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND))
		g_info("Skipping menu %s: %s", path, error->message);
	else
		g_warning("Skipping menu %s: %s", path, error->message);
}

/* Load a file along with everything that it merges. Returns NULL on failure. */
static MenuNode *load_file(Loader *loader, const char *path, const OpenFile *parent, uint32_t depth)
{
	g_autoptr(GError) error = NULL;
	/* Links must not hide a cycle. */
	char *real_path = realpath(path, NULL);
	const OpenFile file = { .parent = parent, .path = real_path != NULL ? real_path : path };
	MenuNode *menu = NULL;

	if (is_open(parent, file.path)) {
		g_warning("Not merging %s into itself", path);
		goto cleanup;
	}
	if (loader->n_files >= MAX_FILES) {
		g_warning("Not merging %s, there are too many menu files", path);
		goto cleanup;
	}
	loader->n_files++;

	menu = menu_parse_file(path, &error);
	if (menu == NULL) {
		log_skipped(path, error);
		goto cleanup;
	}
	g_debug("Loaded menu %s", path);
	resolve_merges(loader, menu, &file, depth);

cleanup:
	free(real_path);
	return menu;
}

static gint compare_strings(gconstpointer a, gconstpointer b)
{
	return strcmp(a, b);
}

/* The specification leaves the order open. Sort, to be independent of the
 * order in the file system. */
static GPtrArray *list_menu_files(const char *directory)
{
	GPtrArray *paths = g_ptr_array_new_with_free_func(g_free);
	g_autoptr(GError) error = NULL;
	g_autoptr(GDir) dir = g_dir_open(directory, 0, &error);

	if (dir == NULL) {
		if (!g_error_matches(error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
			g_warning("Cannot read %s: %s", directory, error->message);
		return paths;
	}
	for (const char *name = g_dir_read_name(dir); name != NULL; name = g_dir_read_name(dir)) {
		if (g_str_has_suffix(name, ".menu"))
			g_ptr_array_add(paths, g_build_filename(directory, name, NULL));
	}
	g_ptr_array_sort_values(paths, compare_strings);
	return paths;
}

/* The same file in the next menu directory after the one `path` is in, or NULL. */
static char *find_parent_file(const MenuPaths *paths, const char *path)
{
	const char *relative = NULL;

	for (const char *const *p = paths->menu_dirs; *p != NULL; p++) {
		if (relative == NULL) {
			size_t length = strlen(*p);
			if (g_str_has_prefix(path, *p) && path[length] == '/')
				relative = path + length + 1;
			continue;
		}
		g_autofree char *candidate = g_build_filename(*p, relative, NULL);
		if (g_file_test(candidate, G_FILE_TEST_EXISTS))
			return g_steal_pointer(&candidate);
	}
	return NULL;
}

/* Describe a directory of a hierarchy from before the menu specification. The
 * caller has to check the limit. */
static MenuNode *convert_legacy(Loader *loader, const char *path, const char *prefix, uint32_t depth)
{
	g_autofree char *name = g_path_get_basename(path);
	MenuNode *menu = menu_node_new(NODE_MENU, name, NULL);
	g_autofree char *description = g_build_filename(path, ".directory", NULL);

	loader->n_legacy_dirs++;
	menu_node_append(menu, menu_node_new(NODE_LEGACY_APP_DIR, path, prefix));
	menu_node_append(menu, menu_node_new(NODE_DIRECTORY_DIR, path, NULL));
	if (g_file_test(description, G_FILE_TEST_EXISTS))
		menu_node_append(menu, menu_node_new(NODE_DIRECTORY, ".directory", NULL));
	MenuNode *include = menu_node_append(menu, menu_node_new(NODE_INCLUDE, NULL, NULL));
	menu_node_append(include, menu_node_new(NODE_RULE_LEGACY, path, NULL));

	if (depth >= MENU_MAX_DEPTH)
		return menu;
	g_autoptr(GDir) dir = g_dir_open(path, 0, NULL);
	for (const char *item = dir != NULL ? g_dir_read_name(dir) : NULL; item != NULL;
	     item = g_dir_read_name(dir)) {
		g_autofree char *child = g_build_filename(path, item, NULL);
		/* Not following links avoids loops. */
		if (!g_file_test(child, G_FILE_TEST_IS_DIR) || g_file_test(child, G_FILE_TEST_IS_SYMLINK))
			continue;
		if (loader->n_legacy_dirs >= MAX_LEGACY_DIRS)
			break;
		menu_node_append(menu, convert_legacy(loader, child, prefix, depth + 1));
	}
	return menu;
}

/* Put the content of `source` in place of what was at `index`, and free it.
 * Returns the index of the first child behind it. */
static size_t splice(MenuNode *menu, size_t index, MenuNode *source)
{
	size_t n = source != NULL ? menu_node_count(source) : 0;

	if (source != NULL)
		menu_node_insert_children(menu, index, source);
	menu_node_free(source);
	return index + n;
}

/* Insert one node of `type` per path, those with low precedence first, because
 * the last one wins. */
static size_t insert_paths(MenuNode *menu, size_t index, MenuNodeType type, const char *const *paths,
                           const char *subdirectory)
{
	size_t n = 0;

	for (; *paths != NULL; paths++, n++) {
		g_autofree char *path = g_build_filename(*paths, subdirectory, NULL);
		menu_node_insert(menu, index, menu_node_new(type, path, NULL));
	}
	return index + n;
}

/* Of several children of the given type with the same text, keep the last. */
static void drop_duplicates(MenuNode *menu, MenuNodeType type)
{
	g_autoptr(GHashTable) seen = g_hash_table_new(g_str_hash, g_str_equal);

	for (size_t i = menu_node_count(menu); i > 0; i--) {
		const MenuNode *child = menu_node_child(menu, i - 1);
		if (child->type != type)
			continue;
		/* Look first: adding a known key again would replace the pointer to it. */
		if (g_hash_table_contains(seen, child->text))
			menu_node_free(menu_node_steal(menu, i - 1));
		else
			g_hash_table_add(seen, child->text);
	}
}

/* Expand <DefaultMergeDirs> in place, so that it takes part in the search for
 * duplicates. The directory name does not depend on $XDG_MENU_PREFIX. */
static void expand_default_merge_dirs(const MenuPaths *paths, MenuNode *menu)
{
	for (size_t i = 0; i < menu_node_count(menu);) {
		if (menu_node_child(menu, i)->type != NODE_DEFAULT_MERGE_DIRS) {
			i++;
			continue;
		}
		menu_node_free(menu_node_steal(menu, i));
		i = insert_paths(menu, i, NODE_MERGE_DIR, paths->menu_dirs, "applications-merged");
	}
}

/* Replace all elements that refer to other files by the content of the files. */
static void resolve_merges(Loader *loader, MenuNode *menu, const OpenFile *file, uint32_t depth)
{
	expand_default_merge_dirs(loader->paths, menu);
	drop_duplicates(menu, NODE_MERGE_FILE);
	drop_duplicates(menu, NODE_MERGE_DIR);
	drop_duplicates(menu, NODE_LEGACY_DIR);

	for (size_t i = 0; i < menu_node_count(menu);) {
		const MenuNode *child = menu_node_child(menu, i);
		if (child->type == NODE_MENU && depth < MENU_MAX_DEPTH) {
			resolve_merges(loader, menu_node_child(menu, i), file, depth + 1);
			i++;
			continue;
		}
		if (child->type != NODE_MERGE_FILE && child->type != NODE_MERGE_PARENT &&
		    child->type != NODE_MERGE_DIR && child->type != NODE_LEGACY_DIR && child->type != NODE_MENU) {
			i++;
			continue;
		}

		g_autoptr(MenuNode) taken = menu_node_steal(menu, i);
		if (taken->type == NODE_MENU) {
			g_warning("Ignoring the menu \"%s\", it is nested too deeply", taken->text);
		} else if (taken->type == NODE_MERGE_FILE) {
			i = splice(menu, i, load_file(loader, taken->text, file, depth));
		} else if (taken->type == NODE_MERGE_PARENT) {
			g_autofree char *path = find_parent_file(loader->paths, taken->text);
			if (path != NULL)
				i = splice(menu, i, load_file(loader, path, file, depth));
		} else if (taken->type == NODE_MERGE_DIR) {
			g_autoptr(GPtrArray) paths = list_menu_files(taken->text);
			for (size_t k = 0; k < paths->len; k++)
				i = splice(menu, i, load_file(loader, g_ptr_array_index(paths, k), file, depth));
		} else if (loader->n_legacy_dirs < MAX_LEGACY_DIRS && g_file_test(taken->text, G_FILE_TEST_IS_DIR)) {
			i = splice(menu, i, convert_legacy(loader, taken->text, taken->extra, depth));
			if (loader->n_legacy_dirs >= MAX_LEGACY_DIRS)
				g_warning("Not all of %s is shown, there are too many legacy directories", taken->text);
		}
	}
}

static void expand_default_dirs(const MenuPaths *paths, MenuNode *menu)
{
	for (size_t i = 0; i < menu_node_count(menu);) {
		MenuNodeType type = menu_node_child(menu, i)->type;
		if (type == NODE_DEFAULT_APP_DIRS) {
			menu_node_free(menu_node_steal(menu, i));
			i = insert_paths(menu, i, NODE_APP_DIR, paths->app_dirs, NULL);
		} else if (type == NODE_DEFAULT_DIRECTORY_DIRS) {
			menu_node_free(menu_node_steal(menu, i));
			i = insert_paths(menu, i, NODE_DIRECTORY_DIR, paths->directory_dirs, NULL);
		} else {
			i++;
		}
	}
}

/* Move the content of all submenus with the same name into the last of them. */
static void join_submenus(MenuNode *menu)
{
	/* Name -> the menu to keep. The names belong to the menus. */
	g_autoptr(GHashTable) kept = g_hash_table_new(g_str_hash, g_str_equal);

	for (size_t i = menu_node_count(menu); i > 0; i--) {
		MenuNode *child = menu_node_child(menu, i - 1);
		if (child->type != NODE_MENU)
			continue;
		MenuNode *last = g_hash_table_lookup(kept, child->text);
		if (last == NULL) {
			g_hash_table_insert(kept, child->text, child);
			continue;
		}
		/* Going backwards, everything in `last` comes later in the file. */
		menu_node_insert_children(last, 0, child);
		menu_node_free(menu_node_steal(menu, i - 1));
	}
}

static void consolidate(MenuNode *menu, const MenuPaths *paths)
{
	join_submenus(menu);
	expand_default_dirs(paths, menu);
	drop_duplicates(menu, NODE_APP_DIR);
	drop_duplicates(menu, NODE_LEGACY_APP_DIR);
	drop_duplicates(menu, NODE_DIRECTORY_DIR);
	drop_duplicates(menu, NODE_DIRECTORY);

	for (size_t i = 0; i < menu_node_count(menu); i++) {
		MenuNode *child = menu_node_child(menu, i);
		if (child->type == NODE_MENU)
			consolidate(child, paths);
	}
}

/* Split a menu path. Returns NULL if it names no submenu or is too deep. */
static char **split_path(const char *path)
{
	g_autoptr(GStrvBuilder) builder = g_strv_builder_new();
	g_auto(GStrv) parts = g_strsplit(path, "/", -1);
	size_t n = 0;

	for (char **p = parts; *p != NULL; p++) {
		if (**p != '\0') {
			g_strv_builder_add(builder, *p);
			n++;
		}
	}
	return n > 0 && n <= MENU_MAX_DEPTH ? g_strv_builder_end(builder) : NULL;
}

/* Find a direct submenu. If `index` is not NULL, it receives the position. */
static MenuNode *find_submenu(const MenuNode *menu, const char *name, size_t *index)
{
	/* The last one counts, as in join_submenus(). */
	for (size_t i = menu_node_count(menu); i > 0; i--) {
		MenuNode *child = menu_node_child(menu, i - 1);
		if (child->type == NODE_MENU && g_str_equal(child->text, name)) {
			if (index != NULL)
				*index = i - 1;
			return child;
		}
	}
	return NULL;
}

/* Take the menu out of the tree. Returns NULL if it does not exist. */
static MenuNode *detach(MenuNode *menu, char *const *path)
{
	size_t index = 0;

	for (; path[1] != NULL; path++) {
		menu = find_submenu(menu, path[0], NULL);
		if (menu == NULL)
			return NULL;
	}
	return find_submenu(menu, path[0], &index) != NULL ? menu_node_steal(menu, index) : NULL;
}

/* Put a menu at the given path, creating the menus on the way to it. */
static void attach(MenuNode *menu, char *const *path, MenuNode *moved)
{
	for (; path[1] != NULL; path++) {
		MenuNode *child = find_submenu(menu, path[0], NULL);
		menu = child != NULL ? child : menu_node_append(menu, menu_node_new(NODE_MENU, path[0], NULL));
	}

	MenuNode *target = find_submenu(menu, path[0], NULL);
	if (target != NULL) {
		menu_node_insert_children(target, 0, moved);
		menu_node_free(moved);
		return;
	}
	g_free(moved->text);
	moved->text = g_strdup(path[0]);
	menu_node_append(menu, moved);
}

static bool begins_with(char *const *path, char *const *start)
{
	for (; *start != NULL; path++, start++) {
		if (*path == NULL || !g_str_equal(*path, *start))
			return false;
	}
	return true;
}

static bool move_menu(MenuNode *menu, const MenuNode *move)
{
	g_auto(GStrv) old = split_path(move->text);
	g_auto(GStrv) new = split_path(move->extra);

	/* A menu cannot become part of itself. */
	if (old == NULL || new == NULL || begins_with(new, old)) {
		g_info("Ignoring the move of menu \"%s\" to \"%s\"", move->text, move->extra);
		return false;
	}
	MenuNode *moved = detach(menu, old);
	if (moved == NULL)
		return false;
	attach(menu, new, moved);
	return true;
}

/* Carry out all moves, the innermost menus first. */
static bool resolve_moves(MenuNode *menu)
{
	bool changed = false;

	for (size_t i = 0; i < menu_node_count(menu); i++) {
		MenuNode *child = menu_node_child(menu, i);
		if (child->type == NODE_MENU)
			changed |= resolve_moves(child);
	}

	g_autoptr(GPtrArray) moves = g_ptr_array_new_with_free_func((GDestroyNotify)menu_node_free);
	for (size_t i = 0; i < menu_node_count(menu);) {
		if (menu_node_child(menu, i)->type == NODE_MOVE)
			g_ptr_array_add(moves, menu_node_steal(menu, i));
		else
			i++;
	}
	for (size_t i = 0; i < moves->len; i++)
		changed |= move_menu(menu, g_ptr_array_index(moves, i));
	return changed;
}

static void drop_deleted(MenuNode *menu)
{
	for (size_t i = menu_node_count(menu); i > 0; i--) {
		MenuNode *child = menu_node_child(menu, i - 1);
		if (child->type != NODE_MENU)
			continue;
		if (menu_node_flag(child, NODE_DELETED, NODE_NOT_DELETED))
			menu_node_free(menu_node_steal(menu, i - 1));
		else
			drop_deleted(child);
	}
}

/* Moves may put a menu deeper than any file could. */
static void limit_depth(MenuNode *menu, uint32_t depth)
{
	for (size_t i = menu_node_count(menu); i > 0; i--) {
		MenuNode *child = menu_node_child(menu, i - 1);
		if (child->type != NODE_MENU)
			continue;
		if (depth >= MENU_MAX_DEPTH)
			menu_node_free(menu_node_steal(menu, i - 1));
		else
			limit_depth(child, depth + 1);
	}
}

/* The steps after all files are loaded. */
static void finish_tree(MenuNode *root, const MenuPaths *paths)
{
	consolidate(root, paths);
	if (resolve_moves(root))
		consolidate(root, paths);
	drop_deleted(root);
	limit_depth(root, 0);
}

/* A drop-in is always merged, whether or not the menu file asks for it. */
static void ensure_merge_dirs(MenuNode *root)
{
	if (menu_node_last(root, NODE_DEFAULT_MERGE_DIRS) == NULL)
		menu_node_append(root, menu_node_new(NODE_DEFAULT_MERGE_DIRS, NULL, NULL));
}

/* Returns NULL if there is no usable menu file. `*path` is owned by the caller. */
static MenuNode *load_main_file(const MenuPaths *paths, char **path)
{
	g_autofree char *name = g_strconcat(paths->prefix != NULL ? paths->prefix : "", "applications.menu", NULL);

	for (const char *const *p = paths->menu_dirs; *p != NULL; p++) {
		g_autofree char *candidate = g_build_filename(*p, name, NULL);
		g_autoptr(GError) error = NULL;
		MenuNode *root = menu_parse_file(candidate, &error);
		if (root != NULL) {
			g_info("Using menu %s", candidate);
			*path = g_steal_pointer(&candidate);
			return root;
		}
		log_skipped(candidate, error);
	}
	return NULL;
}

MenuNode *menu_merge_load(const MenuPaths *paths)
{
	g_return_val_if_fail(paths != NULL && paths->menu_dirs != NULL, NULL);
	g_return_val_if_fail(paths->app_dirs != NULL && paths->directory_dirs != NULL, NULL);

	Loader loader = { .paths = paths };
	g_autofree char *path = NULL;
	MenuNode *root = load_main_file(paths, &path);

	if (root == NULL) {
		g_info("Using the main categories");
		root = virtual_menu_new();
		resolve_merges(&loader, root, NULL, 0);
	} else {
		char *real_path = realpath(path, NULL);
		const OpenFile file = { .path = real_path != NULL ? real_path : path };
		ensure_merge_dirs(root);
		resolve_merges(&loader, root, &file, 0);
		free(real_path);
	}
	finish_tree(root, paths);
	return root;
}
