/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/launch.h"

#include "model/parse_desktop.h"

#include <errno.h>
#include <gio/gdesktopappinfo.h>
#include <glib/gi18n.h>
#include <glib/gstdio.h>

bool launch_set_directory(const char *path, GError **error)
{
	g_return_val_if_fail(path != NULL, false);

	if (g_chdir(path) != 0) {
		int saved_errno = errno;
		g_set_error(error, G_IO_ERROR, g_io_error_from_errno(saved_errno),
		            "Cannot change to directory \"%s\": %s", path, g_strerror(saved_errno));
		return false;
	}
	return true;
}

char *launch_terminal_exec(const char *terminal, const char *exec, GError **error)
{
	g_return_val_if_fail(terminal != NULL && exec != NULL, NULL);

	g_auto(GStrv) argv = NULL;
	if (!g_shell_parse_argv(terminal, NULL, &argv, error)) {
		g_prefix_error_literal(error, _("$TERMINAL is invalid: "));
		return NULL;
	}

	GString *command = g_string_new(NULL);
	for (char **p = argv; *p != NULL; p++) {
		g_autofree char *quoted = g_shell_quote(*p);
		g_string_append(command, quoted);
		g_string_append_c(command, ' ');
	}
	/* A percent sign would otherwise start a field code. */
	g_string_replace(command, "%", "%%", 0);
	g_string_append(command, "-e ");
	g_string_append(command, exec);
	return g_string_free_and_steal(command);
}

/* GLib finds only a fixed set of terminals, so wrap the command ourselves. */
static GDesktopAppInfo *load_in_terminal(const char *path, const char *terminal, GError **error)
{
	g_autoptr(GKeyFile) file = parse_desktop_load(path, error);
	if (file == NULL)
		return NULL;

	g_autofree char *exec = g_key_file_get_string(file, G_KEY_FILE_DESKTOP_GROUP,
	                                              G_KEY_FILE_DESKTOP_KEY_EXEC, error);
	if (exec == NULL)
		return NULL;
	g_autofree char *command = launch_terminal_exec(terminal, exec, error);
	if (command == NULL)
		return NULL;

	g_key_file_set_string(file, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_EXEC, command);
	g_key_file_set_boolean(file, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_TERMINAL, FALSE);

	GDesktopAppInfo *info = g_desktop_app_info_new_from_keyfile(file);
	if (info == NULL)
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
		            _("The terminal \"%s\" from $TERMINAL cannot be started"), terminal);
	return info;
}

static GDesktopAppInfo *load_app_info(DesktopEntry *entry, GError **error)
{
	const char *path = desktop_entry_get_path(entry);
	const char *terminal = g_getenv("TERMINAL");

	if (desktop_entry_get_terminal(entry) && terminal != NULL && *terminal != '\0')
		return load_in_terminal(path, terminal, error);

	GDesktopAppInfo *info = g_desktop_app_info_new_from_filename(path);
	if (info == NULL)
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
		            _("\"%s\" is no longer a valid application"), path);
	return info;
}

static void on_launched(GObject *source, GAsyncResult *result, gpointer user_data)
{
	g_autoptr(GTask) task = user_data;
	GError *error = NULL;

	if (g_app_info_launch_uris_finish(G_APP_INFO(source), result, &error))
		g_task_return_boolean(task, TRUE);
	else
		g_task_return_error(task, error);
}

void launch_entry_async(DesktopEntry *entry, GAppLaunchContext *context,
                        GCancellable *cancellable, GAsyncReadyCallback callback,
                        gpointer user_data)
{
	g_return_if_fail(DESKTOP_IS_ENTRY(entry));

	GError *error = NULL;
	g_autoptr(GTask) task = g_task_new(entry, cancellable, callback, user_data);

	g_autoptr(GDesktopAppInfo) info = load_app_info(entry, &error);
	if (info == NULL) {
		g_task_return_error(task, error);
		return;
	}

	/* $PWD still names the directory that glnch was started from. */
	g_autoptr(GAppLaunchContext) environment =
		context != NULL ? g_object_ref(context) : g_app_launch_context_new();
	g_app_launch_context_unsetenv(environment, "PWD");

	g_info("Launching %s", desktop_entry_get_id(entry));
	g_app_info_launch_uris_async(G_APP_INFO(info), NULL, environment, cancellable, on_launched,
	                             g_steal_pointer(&task));
}

bool launch_entry_finish(GAsyncResult *result, GError **error)
{
	g_return_val_if_fail(G_IS_TASK(result), false);
	return g_task_propagate_boolean(G_TASK(result), error);
}
