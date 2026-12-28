/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/virtual_menu.h"

#include <glib/gi18n.h>

/* The main categories registered in the Desktop Menu Specification. The names
 * are translated later on, like those in menu files. */
static const struct {
	const char *category;
	const char *name;
} submenus[] = {
	{ "AudioVideo", NC_("menu", "Multimedia") },
	{ "Audio", NC_("menu", "Audio") },
	{ "Video", NC_("menu", "Video") },
	{ "Development", NC_("menu", "Development") },
	{ "Education", NC_("menu", "Education") },
	{ "Game", NC_("menu", "Games") },
	{ "Graphics", NC_("menu", "Graphics") },
	{ "HealthFitness", NC_("menu", "Health & Fitness") },
	{ "Network", NC_("menu", "Network") },
	{ "Office", NC_("menu", "Office") },
	{ "Science", NC_("menu", "Science") },
	{ "Settings", NC_("menu", "Settings") },
	{ "System", NC_("menu", "System") },
	{ "Utility", NC_("menu", "Utilities") },
};

/* Other names that are common in menu files and often lack a translation. */
G_GNUC_UNUSED static const char *const common_names[] = {
	NC_("menu", "Accessories"),
	NC_("menu", "Administration"),
	NC_("menu", "Applications"),
	NC_("menu", "Internet"),
	NC_("menu", "Lost & Found"),
	NC_("menu", "Other"),
	NC_("menu", "Preferences"),
	NC_("menu", "Programming"),
	NC_("menu", "Sound & Video"),
	NC_("menu", "System Tools"),
	NC_("menu", "Universal Access"),
};

MenuNode *virtual_menu_new(void)
{
	MenuNode *root = menu_node_new(NODE_MENU, NULL, NULL);

	menu_node_append(root, menu_node_new(NODE_DEFAULT_APP_DIRS, NULL, NULL));
	menu_node_append(root, menu_node_new(NODE_DEFAULT_DIRECTORY_DIRS, NULL, NULL));

	/* Not simply everything: that would leave nothing for a drop-in menu that
	 * asks for unallocated applications. */
	menu_node_append(root, menu_node_new(NODE_ONLY_UNALLOCATED, NULL, NULL));
	MenuNode *rest = menu_node_append(root, menu_node_new(NODE_INCLUDE, NULL, NULL));
	menu_node_append(rest, menu_node_new(NODE_RULE_ALL, NULL, NULL));

	for (size_t i = 0; i < G_N_ELEMENTS(submenus); i++) {
		MenuNode *menu = menu_node_append(root, menu_node_new(NODE_MENU, submenus[i].name, NULL));
		MenuNode *include = menu_node_append(menu, menu_node_new(NODE_INCLUDE, NULL, NULL));
		menu_node_append(include, menu_node_new(NODE_RULE_CATEGORY, submenus[i].category, NULL));
	}

	/* Last, so that drop-ins can change everything above. */
	menu_node_append(root, menu_node_new(NODE_DEFAULT_MERGE_DIRS, NULL, NULL));
	return root;
}
