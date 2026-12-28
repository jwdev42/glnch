/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/parse_desktop.h"

#include "common/i18n.h"
#include "common/read_file.h"

#include <gio/gio.h>
#include <glib/gi18n.h>

/* Real files stay far below this, even with every translation included. */
enum { MAX_FILE_SIZE = 1024 * 1024 };

static const char group[] = G_KEY_FILE_DESKTOP_GROUP;

GKeyFile *parse_desktop_load(const char *path, GError **error)
{
	g_return_val_if_fail(path != NULL, NULL);

	g_autofree char *data = NULL;
	size_t length = 0;
	if (!read_file(path, MAX_FILE_SIZE, &data, &length, error))
		return NULL;

	g_autoptr(GKeyFile) file = g_key_file_new();
	if (!g_key_file_load_from_data(file, data, length, G_KEY_FILE_NONE, error))
		return NULL;
	if (!g_key_file_has_group(file, group)) {
		g_set_error(error, G_KEY_FILE_ERROR, G_KEY_FILE_ERROR_GROUP_NOT_FOUND,
		            "Group [%s] is missing", group);
		return NULL;
	}
	return g_steal_pointer(&file);
}

/* A missing or malformed boolean counts as false. */
static bool get_flag(GKeyFile *file, const char *key)
{
	return g_key_file_get_boolean(file, group, key, NULL);
}

/* What is needed to translate the keys of a file. */
typedef struct {
	GKeyFile *file;
	char **locales; /* to look for, best first */
	char *domain;   /* gettext domain of the application, or NULL */
} Translator;

/* Whether `name` is like "sr_YU" and `previous` like "sr@Latn", with the same language. */
static bool belongs_before(const char *name, const char *previous)
{
	size_t length = strcspn(previous, "_@");

	return previous[length] == '@' && strncmp(name, previous, length) == 0 && name[length] == '_' &&
		strchr(name, '@') == NULL;
}

/* The user's locales in the order that the Desktop Entry Specification demands:
 * "sr_YU" before "sr@Latn". GLib has it the other way round. */
static char **list_locales(void)
{
	const char *const *names = g_get_language_names();
	/* Stays empty in the C locale. */
	char **locales = g_new0(char *, g_strv_length((char **)names) + 1);
	size_t n = 0;

	for (const char *const *p = names; *p != NULL; p++) {
		/* Keys never include an encoding, and the plain key stands for "C". */
		if (strchr(*p, '.') != NULL || g_str_equal(*p, "C"))
			continue;
		locales[n] = g_strdup(*p);
		if (n > 0 && belongs_before(locales[n], locales[n - 1])) {
			char *previous = locales[n - 1];
			locales[n - 1] = locales[n];
			locales[n] = previous;
		}
		n++;
	}
	return locales;
}

/* Some vendors keep translations in the catalogue of the application instead of
 * the file. The name of the key that tells its domain varies. */
static char *find_gettext_domain(GKeyFile *file)
{
	g_auto(GStrv) keys = g_key_file_get_keys(file, group, NULL, NULL);

	for (char **p = keys; p != NULL && *p != NULL; p++) {
		if (g_str_has_prefix(*p, "X-") && g_str_has_suffix(*p, "-Gettext-Domain"))
			return g_key_file_get_string(file, group, *p, NULL);
	}
	return NULL;
}

static void translator_init(Translator *self, GKeyFile *file)
{
	self->file = file;
	self->locales = list_locales();
	self->domain = find_gettext_domain(file);
}

static void translator_clear(Translator *self)
{
	g_strfreev(self->locales);
	g_free(self->domain);
}

G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC(Translator, translator_clear)

/* The name of the key with the best translation, `key` itself if there is none. */
static char *find_key(const Translator *self, const char *key)
{
	for (char **p = self->locales; *p != NULL; p++) {
		g_autofree char *localized = g_strdup_printf("%s[%s]", key, *p);
		g_autofree char *value = g_key_file_get_string(self->file, group, localized, NULL);
		if (value != NULL)
			return g_steal_pointer(&localized);
	}
	return g_strdup(key);
}

/* Optional single-line text: missing, malformed and blank values all become NULL.
 * `is_translated` may be NULL. */
static char *get_text(const Translator *self, const char *key, bool *is_translated)
{
	g_autofree char *found = find_key(self, key);
	char *text = g_key_file_get_string(self->file, group, found, NULL);
	bool translated = !g_str_equal(found, key);

	if (text != NULL && !translated && self->domain != NULL) {
		char *foreign = g_strdup(i18n_translate_foreign(self->domain, text));
		translated = !g_str_equal(foreign, text);
		g_free(text);
		text = foreign;
	}
	/* Values may contain escaped line breaks, which would distort the layout. */
	for (char *p = text; p != NULL && *p != '\0'; p++) {
		if (g_ascii_iscntrl(*p))
			*p = ' ';
	}
	if (text != NULL && *g_strstrip(text) == '\0')
		g_clear_pointer(&text, g_free);
	if (is_translated != NULL)
		*is_translated = translated;
	return text;
}

/* An icon may differ by locale, but is no text for a catalogue. */
static char *get_icon(const Translator *self)
{
	g_autofree char *key = find_key(self, G_KEY_FILE_DESKTOP_KEY_ICON);
	char *icon = g_key_file_get_string(self->file, group, key, NULL);

	if (icon != NULL && *g_strstrip(icon) == '\0')
		g_clear_pointer(&icon, g_free);
	return icon;
}

static bool list_contains(char **list, const char *item)
{
	return list != NULL && g_strv_contains((const char *const *)list, item);
}

/* The first desktop in $XDG_CURRENT_DESKTOP that either list names decides. */
static bool shown_in_current_desktop(GKeyFile *file)
{
	g_auto(GStrv) only = g_key_file_get_string_list(file, group, G_KEY_FILE_DESKTOP_KEY_ONLY_SHOW_IN,
	                                                NULL, NULL);
	g_auto(GStrv) not = g_key_file_get_string_list(file, group, G_KEY_FILE_DESKTOP_KEY_NOT_SHOW_IN,
	                                               NULL, NULL);
	const char *current = g_getenv("XDG_CURRENT_DESKTOP");
	g_auto(GStrv) desktops = g_strsplit(current != NULL ? current : "", ":", -1);

	for (char **p = desktops; *p != NULL; p++) {
		if (list_contains(only, *p))
			return true;
		if (list_contains(not, *p))
			return false;
	}
	return only == NULL;
}

static bool program_exists(const char *program)
{
	g_autofree char *found = g_find_program_in_path(program);
	return found != NULL;
}

/* The specification forbids running a command with an unknown field code. */
static bool has_valid_field_codes(const char *exec)
{
	static const char known[] = "fFuUickdDnNvm%"; /* some are deprecated, but known */

	for (const char *p = strchr(exec, '%'); p != NULL; p = strchr(p + 2, '%')) {
		if (p[1] == '\0' || strchr(known, p[1]) == NULL)
			return false;
	}
	return true;
}

/* Check the command. `*installed` tells whether its program can be found. */
static bool check_exec(GKeyFile *file, bool *installed, GError **error)
{
	g_autofree char *exec = g_key_file_get_string(file, group, G_KEY_FILE_DESKTOP_KEY_EXEC, NULL);
	g_auto(GStrv) argv = NULL;

	if (exec == NULL) {
		/* Applications started through D-Bus may omit the command. */
		*installed = true;
		if (get_flag(file, G_KEY_FILE_DESKTOP_KEY_DBUS_ACTIVATABLE))
			return true;
		g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Exec is missing or invalid");
		return false;
	}
	if (!g_shell_parse_argv(exec, NULL, &argv, error)) {
		g_prefix_error_literal(error, "Exec is invalid: ");
		return false;
	}
	if (!has_valid_field_codes(exec)) {
		g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Exec has an unknown field code");
		return false;
	}
	*installed = program_exists(argv[0]);
	return true;
}

ParseResult parse_desktop_file(const char *path, const char *id, const DataRoot *root,
                               DesktopEntry **entry, GError **error)
{
	g_return_val_if_fail(path != NULL && id != NULL && root != NULL && entry != NULL, PARSE_FAILED);

	*entry = NULL;
	g_autoptr(GKeyFile) file = parse_desktop_load(path, error);
	if (file == NULL)
		return PARSE_FAILED;

	/* Checked first: an override that only hides an application may lack all
	 * other keys. */
	if (get_flag(file, G_KEY_FILE_DESKTOP_KEY_HIDDEN)) {
		g_debug("%s: masked, Hidden is set", path);
		return PARSE_MASKED;
	}
	if (get_flag(file, G_KEY_FILE_DESKTOP_KEY_NO_DISPLAY)) {
		g_debug("%s: masked, NoDisplay is set", path);
		return PARSE_MASKED;
	}

	g_autofree char *type = g_key_file_get_string(file, group, G_KEY_FILE_DESKTOP_KEY_TYPE, error);
	if (type == NULL)
		return PARSE_FAILED;
	if (!g_str_equal(type, G_KEY_FILE_DESKTOP_TYPE_APPLICATION)) {
		g_debug("%s: masked, type is \"%s\"", path, type);
		return PARSE_MASKED;
	}

	g_auto(Translator) translator = { 0 };
	translator_init(&translator, file);
	g_autofree char *name = get_text(&translator, G_KEY_FILE_DESKTOP_KEY_NAME, NULL);
	if (name == NULL) {
		g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Name is missing or invalid");
		return PARSE_FAILED;
	}

	bool installed = false;
	if (!check_exec(file, &installed, error))
		return PARSE_FAILED;
	g_autofree char *try_exec = g_key_file_get_string(file, group, G_KEY_FILE_DESKTOP_KEY_TRY_EXEC, NULL);
	if (try_exec != NULL && *try_exec != '\0' && !program_exists(try_exec))
		installed = false;
	if (!installed) {
		g_debug("%s: masked, program is not installed", path);
		return PARSE_MASKED;
	}
	if (!shown_in_current_desktop(file)) {
		g_debug("%s: masked, not meant for this desktop", path);
		return PARSE_MASKED;
	}

	g_autofree char *generic_name = get_text(&translator, G_KEY_FILE_DESKTOP_KEY_GENERIC_NAME, NULL);
	g_autofree char *comment = get_text(&translator, G_KEY_FILE_DESKTOP_KEY_COMMENT, NULL);
	g_autofree char *icon = get_icon(&translator);
	g_autofree char *keywords_key = find_key(&translator, "Keywords");
	g_auto(GStrv) keywords = g_key_file_get_string_list(file, group, keywords_key, NULL, NULL);
	g_auto(GStrv) categories = g_key_file_get_string_list(file, group, G_KEY_FILE_DESKTOP_KEY_CATEGORIES,
	                                                      NULL, NULL);
	static const char *const legacy_categories[] = { "Legacy", NULL };
	const char *const *shown_categories = (const char *const *)categories;
	if (root->legacy && (categories == NULL || *categories == NULL))
		shown_categories = legacy_categories;
	bool is_flatpak = g_key_file_has_key(file, group, "X-Flatpak", NULL);

	*entry = desktop_entry_new(&(DesktopEntryInfo){
		.id = id,
		.path = path,
		.name = name,
		.generic_name = generic_name,
		.comment = comment,
		.icon = icon,
		.keywords = (const char *const *)keywords,
		.categories = shown_categories,
		.scope = root->scope,
		.origin = is_flatpak ? ORIGIN_FLATPAK : root->origin,
		.terminal = get_flag(file, G_KEY_FILE_DESKTOP_KEY_TERMINAL),
	});
	return PARSE_VISIBLE;
}

ParseResult parse_directory_file(const char *path, char **name, GError **error)
{
	g_return_val_if_fail(path != NULL && name != NULL, PARSE_FAILED);

	*name = NULL;
	g_autoptr(GKeyFile) file = parse_desktop_load(path, error);
	if (file == NULL)
		return PARSE_FAILED;
	if (get_flag(file, G_KEY_FILE_DESKTOP_KEY_HIDDEN) || get_flag(file, G_KEY_FILE_DESKTOP_KEY_NO_DISPLAY) ||
	    !shown_in_current_desktop(file))
		return PARSE_MASKED;

	g_autofree char *type = g_key_file_get_string(file, group, G_KEY_FILE_DESKTOP_KEY_TYPE, NULL);
	if (g_strcmp0(type, G_KEY_FILE_DESKTOP_TYPE_DIRECTORY) != 0) {
		g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Type is not Directory");
		return PARSE_FAILED;
	}
	g_auto(Translator) translator = { 0 };
	bool is_translated = false;
	translator_init(&translator, file);
	g_autofree char *text = get_text(&translator, G_KEY_FILE_DESKTOP_KEY_NAME, &is_translated);
	if (text == NULL) {
		g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Name is missing or invalid");
		return PARSE_FAILED;
	}
	/* Our own catalogue knows only common menu names, so it comes last. */
	*name = is_translated ? g_steal_pointer(&text) : g_strdup(i18n_translate_menu(text));
	return PARSE_VISIBLE;
}
