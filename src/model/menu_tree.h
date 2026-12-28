/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <glib.h>
#include <stdbool.h>

/*
 * A menu as described by menu files, before it is applied to the installed
 * applications. It mirrors the XML of the Desktop Menu Specification, because
 * merging is defined in terms of the order of XML elements.
 *
 * The comments tell what `text` and `extra` hold. Paths are absolute.
 */
typedef enum {
	NODE_MENU,      /* name; NULL for the root */
	NODE_DIRECTORY, /* name of a .directory file */

	NODE_APP_DIR, /* path */
	NODE_DEFAULT_APP_DIRS,
	NODE_LEGACY_APP_DIR, /* path; prefix for the desktop file IDs or NULL */
	NODE_DIRECTORY_DIR,  /* path */
	NODE_DEFAULT_DIRECTORY_DIRS,

	NODE_MERGE_FILE,   /* path */
	NODE_MERGE_PARENT, /* path of the file that contains the element */
	NODE_MERGE_DIR,    /* path */
	NODE_DEFAULT_MERGE_DIRS,
	NODE_LEGACY_DIR, /* path; prefix or NULL */

	NODE_DELETED,
	NODE_NOT_DELETED,
	NODE_ONLY_UNALLOCATED,
	NODE_NOT_ONLY_UNALLOCATED,
	NODE_MOVE, /* old menu path; new menu path */

	NODE_INCLUDE, /* children: rules */
	NODE_EXCLUDE, /* children: rules */
	NODE_RULE_FILENAME, /* desktop file ID */
	NODE_RULE_CATEGORY, /* category */
	NODE_RULE_LEGACY,   /* path; matches uncategorized files in this directory */
	NODE_RULE_ALL,
	NODE_RULE_AND, /* children: rules */
	NODE_RULE_OR,  /* children: rules */
	NODE_RULE_NOT, /* children: rules */

	NODE_LAYOUT,         /* children: see below */
	NODE_DEFAULT_LAYOUT, /* children: see below */
	NODE_LAYOUT_MENU,    /* name */
	NODE_LAYOUT_MERGE,   /* position of all menus not mentioned */
} MenuNodeType;

/* The deepest nesting of menus and rules. Protects all recursive functions. */
enum { MENU_MAX_DEPTH = 64 };

typedef struct {
	MenuNodeType type;
	char *text;
	char *extra;
	GPtrArray *children; /* of MenuNode, owned; NULL if there are none */
} MenuNode;

/* The strings are copied and may be NULL. */
MenuNode *menu_node_new(MenuNodeType type, const char *text, const char *extra);
void menu_node_free(MenuNode *node);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(MenuNode, menu_node_free)

size_t menu_node_count(const MenuNode *node);
MenuNode *menu_node_child(const MenuNode *node, size_t index);

/* These take ownership of `child`. The first one returns it for convenience. */
MenuNode *menu_node_append(MenuNode *node, MenuNode *child);
void menu_node_insert(MenuNode *node, size_t index, MenuNode *child);
/* Take a child out; the caller owns it. */
MenuNode *menu_node_steal(MenuNode *node, size_t index);
/* Move all children of `source` to position `index` of `node`. */
void menu_node_insert_children(MenuNode *node, size_t index, MenuNode *source);

/* Whether the last child of one of the two types is an `on`. */
bool menu_node_flag(const MenuNode *node, MenuNodeType on, MenuNodeType off);
/* The last child of a type, or NULL. */
const MenuNode *menu_node_last(const MenuNode *node, MenuNodeType type);
