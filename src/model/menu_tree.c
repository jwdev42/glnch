/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/menu_tree.h"

MenuNode *menu_node_new(MenuNodeType type, const char *text, const char *extra)
{
	MenuNode *node = g_new0(MenuNode, 1);

	node->type = type;
	node->text = g_strdup(text);
	node->extra = g_strdup(extra);
	return node;
}

void menu_node_free(MenuNode *node)
{
	if (node == NULL)
		return;
	g_clear_pointer(&node->children, g_ptr_array_unref);
	g_free(node->text);
	g_free(node->extra);
	g_free(node);
}

size_t menu_node_count(const MenuNode *node)
{
	return node->children != NULL ? node->children->len : 0;
}

MenuNode *menu_node_child(const MenuNode *node, size_t index)
{
	return g_ptr_array_index(node->children, index);
}

void menu_node_insert(MenuNode *node, size_t index, MenuNode *child)
{
	if (node->children == NULL)
		node->children = g_ptr_array_new_with_free_func((GDestroyNotify)menu_node_free);
	g_ptr_array_insert(node->children, (gint)index, child);
}

MenuNode *menu_node_append(MenuNode *node, MenuNode *child)
{
	menu_node_insert(node, menu_node_count(node), child);
	return child;
}

MenuNode *menu_node_steal(MenuNode *node, size_t index)
{
	return g_ptr_array_steal_index(node->children, (guint)index);
}

void menu_node_insert_children(MenuNode *node, size_t index, MenuNode *source)
{
	g_return_if_fail(node != source);

	if (source->children == NULL)
		return;
	size_t n = 0;
	g_autofree gpointer *moved = g_ptr_array_steal(source->children, &n);
	for (size_t i = 0; i < n; i++)
		menu_node_insert(node, index + i, moved[i]);
}

bool menu_node_flag(const MenuNode *node, MenuNodeType on, MenuNodeType off)
{
	for (size_t i = menu_node_count(node); i > 0; i--) {
		MenuNodeType type = menu_node_child(node, i - 1)->type;
		if (type == on || type == off)
			return type == on;
	}
	return false;
}

const MenuNode *menu_node_last(const MenuNode *node, MenuNodeType type)
{
	for (size_t i = menu_node_count(node); i > 0; i--) {
		const MenuNode *child = menu_node_child(node, i - 1);
		if (child->type == type)
			return child;
	}
	return NULL;
}
