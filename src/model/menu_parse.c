/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/menu_parse.h"

#include "common/read_file.h"

#include <libxml/parser.h>
#include <string.h>

/* Real files stay far below this. */
enum { MAX_FILE_SIZE = 1024 * 1024 };

/* What the content of an element means. */
typedef enum {
	CONTENT_NONE,
	CONTENT_TEXT,
	CONTENT_PATH,     /* relative to the menu file */
	CONTENT_CHILDREN, /* other elements */
} Content;

/* Where an element is allowed. */
typedef enum { IN_MENU, IN_RULES, IN_LAYOUT } Context;

typedef struct {
	const char *name;
	MenuNodeType type;
	Context context;
	Content content;
	Context inner;         /* only for CONTENT_CHILDREN */
	const char *attribute; /* kept as `extra`, or NULL */
} Element;

/* Name, MergeFile, Move and Merge need special treatment and are not listed. */
static const Element elements[] = {
	{ "Menu", NODE_MENU, IN_MENU, CONTENT_CHILDREN, IN_MENU, NULL },
	{ "Directory", NODE_DIRECTORY, IN_MENU, CONTENT_TEXT, IN_MENU, NULL },
	{ "AppDir", NODE_APP_DIR, IN_MENU, CONTENT_PATH, IN_MENU, NULL },
	{ "DefaultAppDirs", NODE_DEFAULT_APP_DIRS, IN_MENU, CONTENT_NONE, IN_MENU, NULL },
	{ "DirectoryDir", NODE_DIRECTORY_DIR, IN_MENU, CONTENT_PATH, IN_MENU, NULL },
	{ "DefaultDirectoryDirs", NODE_DEFAULT_DIRECTORY_DIRS, IN_MENU, CONTENT_NONE, IN_MENU, NULL },
	{ "MergeDir", NODE_MERGE_DIR, IN_MENU, CONTENT_PATH, IN_MENU, NULL },
	{ "DefaultMergeDirs", NODE_DEFAULT_MERGE_DIRS, IN_MENU, CONTENT_NONE, IN_MENU, NULL },
	{ "LegacyDir", NODE_LEGACY_DIR, IN_MENU, CONTENT_PATH, IN_MENU, "prefix" },
	{ "Deleted", NODE_DELETED, IN_MENU, CONTENT_NONE, IN_MENU, NULL },
	{ "NotDeleted", NODE_NOT_DELETED, IN_MENU, CONTENT_NONE, IN_MENU, NULL },
	{ "OnlyUnallocated", NODE_ONLY_UNALLOCATED, IN_MENU, CONTENT_NONE, IN_MENU, NULL },
	{ "NotOnlyUnallocated", NODE_NOT_ONLY_UNALLOCATED, IN_MENU, CONTENT_NONE, IN_MENU, NULL },
	{ "Include", NODE_INCLUDE, IN_MENU, CONTENT_CHILDREN, IN_RULES, NULL },
	{ "Exclude", NODE_EXCLUDE, IN_MENU, CONTENT_CHILDREN, IN_RULES, NULL },
	{ "Layout", NODE_LAYOUT, IN_MENU, CONTENT_CHILDREN, IN_LAYOUT, NULL },
	{ "DefaultLayout", NODE_DEFAULT_LAYOUT, IN_MENU, CONTENT_CHILDREN, IN_LAYOUT, NULL },
	{ "Filename", NODE_RULE_FILENAME, IN_RULES, CONTENT_TEXT, IN_RULES, NULL },
	{ "Category", NODE_RULE_CATEGORY, IN_RULES, CONTENT_TEXT, IN_RULES, NULL },
	{ "All", NODE_RULE_ALL, IN_RULES, CONTENT_NONE, IN_RULES, NULL },
	{ "And", NODE_RULE_AND, IN_RULES, CONTENT_CHILDREN, IN_RULES, NULL },
	{ "Or", NODE_RULE_OR, IN_RULES, CONTENT_CHILDREN, IN_RULES, NULL },
	{ "Not", NODE_RULE_NOT, IN_RULES, CONTENT_CHILDREN, IN_RULES, NULL },
	{ "Menuname", NODE_LAYOUT_MENU, IN_LAYOUT, CONTENT_TEXT, IN_LAYOUT, NULL },
};

typedef struct {
	const char *path;
	char *directory;
} Source;

static bool is_element(const xmlNode *xml, const char *name)
{
	return xml->type == XML_ELEMENT_NODE && g_str_equal((const char *)xml->name, name);
}

/* The text of an element without surrounding space, NULL if there is none. Does
 * not use xmlNodeGetContent(), as that expands entities, possibly to gigabytes. */
static char *get_text(const xmlNode *xml)
{
	GString *text = g_string_new(NULL);

	for (const xmlNode *p = xml->children; p != NULL; p = p->next) {
		if ((p->type == XML_TEXT_NODE || p->type == XML_CDATA_SECTION_NODE) && p->content != NULL)
			g_string_append(text, (const char *)p->content);
	}
	char *result = g_strstrip(g_string_free_and_steal(text));
	if (*result == '\0')
		g_clear_pointer(&result, g_free);
	return result;
}

/* NULL if missing or empty. */
static char *get_attribute(const xmlNode *xml, const char *name)
{
	for (const xmlAttr *p = xml->properties; p != NULL; p = p->next) {
		if (g_str_equal((const char *)p->name, name))
			return p->children != NULL ? get_text((const xmlNode *)p) : NULL;
	}
	return NULL;
}

static char *get_path(const xmlNode *xml, const Source *source)
{
	g_autofree char *text = get_text(xml);
	return text != NULL ? g_canonicalize_filename(text, source->directory) : NULL;
}

static void add_merge_file(MenuNode *menu, const xmlNode *xml, const Source *source)
{
	g_autofree char *type = get_attribute(xml, "type");

	if (g_strcmp0(type, "parent") == 0) {
		menu_node_append(menu, menu_node_new(NODE_MERGE_PARENT, source->path, NULL));
		return;
	}
	g_autofree char *path = get_path(xml, source);
	if (path != NULL)
		menu_node_append(menu, menu_node_new(NODE_MERGE_FILE, path, NULL));
}

/* Turns each pair of <Old> and <New> into a node. */
static void add_moves(MenuNode *menu, const xmlNode *xml)
{
	g_autofree char *old = NULL;

	for (const xmlNode *p = xml->children; p != NULL; p = p->next) {
		if (is_element(p, "Old")) {
			g_free(old);
			old = get_text(p);
		} else if (is_element(p, "New") && old != NULL) {
			g_autofree char *new = get_text(p);
			if (new != NULL)
				menu_node_append(menu, menu_node_new(NODE_MOVE, old, new));
			g_clear_pointer(&old, g_free);
		}
	}
}

/* The first <Name> of a menu. Names with a slash could not be told from paths. */
static char *get_menu_name(const xmlNode *xml)
{
	for (const xmlNode *p = xml->children; p != NULL; p = p->next) {
		if (!is_element(p, "Name"))
			continue;
		char *name = get_text(p);
		if (name != NULL && strchr(name, '/') == NULL)
			return name;
		g_free(name);
	}
	return NULL;
}

static const Element *find_element(const xmlNode *xml, Context context)
{
	for (size_t i = 0; i < G_N_ELEMENTS(elements); i++) {
		if (elements[i].context == context && is_element(xml, elements[i].name))
			return &elements[i];
	}
	return NULL;
}

/* Handle the elements that the table does not describe. */
static void add_special(MenuNode *parent, const xmlNode *xml, Context context, const Source *source)
{
	if (context == IN_MENU && is_element(xml, "MergeFile")) {
		add_merge_file(parent, xml, source);
	} else if (context == IN_MENU && is_element(xml, "Move")) {
		add_moves(parent, xml);
	} else if (context == IN_MENU && is_element(xml, "KDELegacyDirs")) {
		g_info("%s: ignoring <KDELegacyDirs>, KDE does not have such directories any more", source->path);
	} else if (context == IN_LAYOUT && is_element(xml, "Merge")) {
		/* The position of applications does not matter, the grid sorts them. */
		g_autofree char *type = get_attribute(xml, "type");
		if (g_strcmp0(type, "files") != 0)
			menu_node_append(parent, menu_node_new(NODE_LAYOUT_MERGE, NULL, NULL));
	} else if (!(context == IN_MENU && is_element(xml, "Name"))) {
		g_debug("%s:%ld: ignoring <%s>", source->path, xmlGetLineNo(xml), (const char *)xml->name);
	}
}

static void add_children(MenuNode *parent, const xmlNode *xml, Context context, const Source *source,
                         uint32_t depth)
{
	if (depth > MENU_MAX_DEPTH) {
		g_warning("%s:%ld: ignoring elements that are nested too deeply", source->path, xmlGetLineNo(xml));
		return;
	}

	for (const xmlNode *p = xml->children; p != NULL; p = p->next) {
		if (p->type != XML_ELEMENT_NODE)
			continue;
		const Element *element = find_element(p, context);
		if (element == NULL) {
			add_special(parent, p, context, source);
			continue;
		}

		g_autofree char *text = NULL;
		g_autofree char *extra = element->attribute != NULL ? get_attribute(p, element->attribute) : NULL;
		if (element->type == NODE_MENU)
			text = get_menu_name(p);
		else if (element->content == CONTENT_TEXT)
			text = get_text(p);
		else if (element->content == CONTENT_PATH)
			text = get_path(p, source);

		bool needs_text = element->type == NODE_MENU || element->content == CONTENT_TEXT ||
			element->content == CONTENT_PATH;
		if (needs_text && text == NULL) {
			g_info("%s:%ld: ignoring <%s> without a valid %s", source->path, xmlGetLineNo(p), element->name,
			       element->type == NODE_MENU ? "name" : "content");
			continue;
		}
		MenuNode *node = menu_node_append(parent, menu_node_new(element->type, text, extra));
		if (element->content == CONTENT_CHILDREN)
			add_children(node, p, element->inner, source, depth + 1);
	}
}

static void on_xml_error(void *user_data, const xmlError *error)
{
	const char *path = user_data;
	g_autofree char *message = g_strdup(error->message != NULL ? error->message : "unknown error");

	g_debug("%s:%d: %s", path, error->line, g_strchomp(message));
}

static xmlDoc *read_document(const char *path, const char *data, size_t length, GError **error)
{
	xmlParserCtxt *context = xmlNewParserCtxt();
	if (context == NULL) {
		g_set_error_literal(error, G_MARKUP_ERROR, G_MARKUP_ERROR_PARSE, "Cannot create an XML parser");
		return NULL;
	}
	xmlCtxtSetErrorHandler(context, on_xml_error, (void *)path);

	/* Neither load the DTD nor anything else that the file refers to. */
	xmlDoc *document = xmlCtxtReadMemory(context, data, (int)length, path, NULL,
	                                     XML_PARSE_NONET | XML_PARSE_NO_XXE);
	if (document == NULL) {
		const xmlError *cause = xmlCtxtGetLastError(context);
		g_autofree char *message =
			g_strdup(cause != NULL && cause->message != NULL ? cause->message : "unknown error");
		g_set_error(error, G_MARKUP_ERROR, G_MARKUP_ERROR_PARSE, "Line %d: %s",
		            cause != NULL ? cause->line : 0, g_strchomp(message));
	}
	xmlFreeParserCtxt(context);
	return document;
}

void menu_parse_init(void)
{
	xmlInitParser();
}

MenuNode *menu_parse_file(const char *path, GError **error)
{
	g_return_val_if_fail(path != NULL && g_path_is_absolute(path), NULL);

	g_autofree char *data = NULL;
	size_t length = 0;
	if (!read_file(path, MAX_FILE_SIZE, &data, &length, error))
		return NULL;
	if (length == 0) {
		g_set_error_literal(error, G_MARKUP_ERROR, G_MARKUP_ERROR_EMPTY, "File is empty");
		return NULL;
	}

	xmlDoc *document = read_document(path, data, length, error);
	if (document == NULL)
		return NULL;

	MenuNode *menu = NULL;
	const xmlNode *root = xmlDocGetRootElement(document);
	if (root == NULL || !is_element(root, "Menu")) {
		g_set_error_literal(error, G_MARKUP_ERROR, G_MARKUP_ERROR_INVALID_CONTENT,
		                    "The root element is not <Menu>");
	} else {
		Source source = { .path = path, .directory = g_path_get_dirname(path) };
		menu = menu_node_new(NODE_MENU, NULL, NULL);
		add_children(menu, root, IN_MENU, &source, 0);
		g_free(source.directory);
	}
	xmlFreeDoc(document);
	return menu;
}
