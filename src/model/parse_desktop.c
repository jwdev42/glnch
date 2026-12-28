/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/parse_desktop.h"

#include <errno.h>
#include <fcntl.h>
#include <gio/gio.h>
#include <sys/stat.h>
#include <unistd.h>

/* Real files stay far below this, even with every translation included. */
enum { MAX_FILE_SIZE = 1024 * 1024 };

static const char group[] = G_KEY_FILE_DESKTOP_GROUP;

static void set_errno_error(GError **error, const char *action, int errnum)
{
	g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errnum), "%s: %s", action,
	            g_strerror(errnum));
}

static bool read_file(const char *path, char **data, size_t *length, GError **error)
{
	bool ok = false;
	char *buffer = NULL;
	struct stat st;

	/* O_NONBLOCK: opening a FIFO must not wait for a writer. */
	int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);
	if (fd < 0) {
		set_errno_error(error, "Cannot open file", errno);
		return false;
	}
	if (fstat(fd, &st) != 0) {
		set_errno_error(error, "Cannot inspect file", errno);
		goto cleanup;
	}
	if (!S_ISREG(st.st_mode)) {
		g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_NOT_REGULAR_FILE, "Not a regular file");
		goto cleanup;
	}
	if (st.st_size > MAX_FILE_SIZE) {
		g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "File is too large");
		goto cleanup;
	}

	size_t size = (size_t)st.st_size;
	size_t used = 0;
	buffer = g_malloc(size + 1);
	while (used < size) {
		ssize_t n = read(fd, buffer + used, size - used);
		if (n < 0 && errno == EINTR)
			continue;
		if (n < 0) {
			set_errno_error(error, "Cannot read file", errno);
			goto cleanup;
		}
		if (n == 0) /* truncated since fstat() */
			break;
		used += (size_t)n;
	}
	buffer[used] = '\0';

	*data = g_steal_pointer(&buffer);
	*length = used;
	ok = true;

cleanup:
	g_free(buffer);
	close(fd);
	return ok;
}

GKeyFile *parse_desktop_load(const char *path, GError **error)
{
	g_return_val_if_fail(path != NULL, NULL);

	g_autofree char *data = NULL;
	size_t length = 0;
	if (!read_file(path, &data, &length, error))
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

/* Optional single-line text: missing, malformed and blank values all become NULL. */
static char *get_text(GKeyFile *file, const char *key)
{
	char *text = g_key_file_get_locale_string(file, group, key, NULL, NULL);

	/* Values may contain escaped line breaks, which would distort the layout. */
	for (char *p = text; p != NULL && *p != '\0'; p++) {
		if (g_ascii_iscntrl(*p))
			*p = ' ';
	}
	if (text != NULL && *g_strstrip(text) == '\0')
		g_clear_pointer(&text, g_free);
	return text;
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
	*installed = program_exists(argv[0]);
	return true;
}

ParseResult parse_desktop_file(const char *path, const char *id, EntryScope scope,
                               EntryOrigin origin, DesktopEntry **entry, GError **error)
{
	g_return_val_if_fail(path != NULL && id != NULL && entry != NULL, PARSE_FAILED);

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

	g_autofree char *name = get_text(file, G_KEY_FILE_DESKTOP_KEY_NAME);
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

	g_autofree char *generic_name = get_text(file, G_KEY_FILE_DESKTOP_KEY_GENERIC_NAME);
	g_autofree char *comment = get_text(file, G_KEY_FILE_DESKTOP_KEY_COMMENT);
	g_autofree char *icon = get_text(file, G_KEY_FILE_DESKTOP_KEY_ICON);
	g_auto(GStrv) keywords = g_key_file_get_locale_string_list(file, group, "Keywords", NULL, NULL, NULL);
	g_auto(GStrv) categories = g_key_file_get_string_list(file, group, G_KEY_FILE_DESKTOP_KEY_CATEGORIES,
	                                                      NULL, NULL);
	if (g_key_file_has_key(file, group, "X-Flatpak", NULL))
		origin = ORIGIN_FLATPAK;

	*entry = desktop_entry_new(&(DesktopEntryInfo){
		.id = id,
		.path = path,
		.name = name,
		.generic_name = generic_name,
		.comment = comment,
		.icon = icon,
		.keywords = (const char *const *)keywords,
		.categories = category_mask_from_names((const char *const *)categories),
		.scope = scope,
		.origin = origin,
		.terminal = get_flag(file, G_KEY_FILE_DESKTOP_KEY_TERMINAL),
	});
	return PARSE_VISIBLE;
}
