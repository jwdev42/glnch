/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "application.h"

#include "common/log.h"
#include "model/launch.h"
#include "view/window.h"

#include <glib/gi18n.h>
#include <stdlib.h>

enum { DEFAULT_GRID_SIZE = 4, MAX_GRID_SIZE = 32 };

struct _LauncherApplication {
	GtkApplication parent_instance;

	/* Both from 1 to MAX_GRID_SIZE. */
	uint32_t grid_columns;
	uint32_t grid_rows;
	bool simple; /* whether to ignore XDG menus */
	bool is_held; /* until the applications are loaded */
};

G_DEFINE_FINAL_TYPE(LauncherApplication, launcher_application, GTK_TYPE_APPLICATION)

static const GOptionEntry options[] = {
	{ "logfile", 0, 0, G_OPTION_ARG_FILENAME, NULL, N_("Append log messages to FILE instead of stderr"),
	  N_("FILE") },
	{ "loglevel", 0, 0, G_OPTION_ARG_STRING, NULL,
	  N_("Least severe level to log: error, critical, warning, message (default), info, debug"), N_("LEVEL") },
	/* Strings, because GApplication drops integer options that are 0. */
	{ "grid-columns", 0, 0, G_OPTION_ARG_STRING, NULL, N_("Columns of the grid, 1 to 32 (default: 4)"), N_("N") },
	{ "grid-rows", 0, 0, G_OPTION_ARG_STRING, NULL, N_("Visible rows of the grid, 1 to 32 (default: 4)"), N_("N") },
	{ "simple", 0, 0, G_OPTION_ARG_NONE, NULL, N_("Ignore XDG menus, just scan desktop files"), NULL },
	G_OPTION_ENTRY_NULL,
};

/* Leaves size alone if the option is not given. */
static bool parse_grid_size(GVariantDict *values, const char *option, uint32_t *size)
{
	const char *text = NULL;
	guint64 value = 0;
	g_autoptr(GError) error = NULL;

	if (!g_variant_dict_lookup(values, option, "&s", &text))
		return true;
	if (!g_ascii_string_to_unsigned(text, 10, 1, MAX_GRID_SIZE, &value, &error)) {
		g_printerr("glnch: --%s: %s\n", option, error->message);
		return false;
	}
	*size = (uint32_t)value;
	return true;
}

/* Returns an exit status, or -1 to go on. */
static gint handle_local_options(GApplication *application, GVariantDict *values)
{
	LauncherApplication *self = LAUNCHER_APPLICATION(application);
	const char *path = NULL;
	const char *level_name = NULL;
	GLogLevelFlags level = G_LOG_LEVEL_MESSAGE;
	g_autoptr(GError) error = NULL;

	g_variant_dict_lookup(values, "logfile", "^&ay", &path);
	g_variant_dict_lookup(values, "loglevel", "&s", &level_name);
	self->simple = g_variant_dict_contains(values, "simple");

	if (level_name != NULL && !log_parse_level(level_name, &level)) {
		g_printerr(_("glnch: unknown log level \"%s\"\n"), level_name);
		return EXIT_FAILURE;
	}
	if (!parse_grid_size(values, "grid-columns", &self->grid_columns) ||
	    !parse_grid_size(values, "grid-rows", &self->grid_rows))
		return EXIT_FAILURE;
	if (!log_init(path, level, &error)) {
		g_printerr("glnch: %s\n", error->message);
		return EXIT_FAILURE;
	}
	return -1;
}

static void launcher_application_startup(GApplication *application)
{
	g_autoptr(GError) error = NULL;

	G_APPLICATION_CLASS(launcher_application_parent_class)->startup(application);

	/* The options are handled by now, so a relative log file is already open. */
	if (!launch_set_directory(g_get_home_dir(), &error))
		g_warning("Applications will not start in the home directory: %s", error->message);

	g_autoptr(GtkCssProvider) css = gtk_css_provider_new();
	gtk_css_provider_load_from_resource(css, "/glnch/style.css");
	gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css),
	                                           GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
}

/* The user may close the window at once. Libraries clean up after themselves when
 * the process exits, which must not happen while the loading thread uses them. */
static void on_state_changed(LauncherApplication *self, GParamSpec *property, AppList *apps)
{
	(void)property;

	bool loading = app_list_get_state(apps) == APP_LIST_LOADING;
	if (loading == self->is_held)
		return;
	self->is_held = loading;
	if (loading)
		g_application_hold(G_APPLICATION(self));
	else
		g_application_release(G_APPLICATION(self));
}

static void launcher_application_activate(GApplication *application)
{
	LauncherApplication *self = LAUNCHER_APPLICATION(application);
	GtkWindow *window = gtk_application_get_active_window(GTK_APPLICATION(application));

	/* A second invocation ends up here in the first process. */
	if (window != NULL) {
		gtk_window_present(window);
		return;
	}

	/* The window keeps the list alive. Show it before looking for applications. */
	g_autoptr(AppList) apps = app_list_new();
	GtkWidget *launcher = launcher_window_new(GTK_APPLICATION(application), apps, self->grid_columns,
	                                          self->grid_rows);
	gtk_window_present(GTK_WINDOW(launcher));
	app_list_load(apps, self->simple);

	g_signal_connect_object(apps, "notify::state", G_CALLBACK(on_state_changed), self, G_CONNECT_SWAPPED);
	on_state_changed(self, NULL, apps);
}

static void launcher_application_class_init(LauncherApplicationClass *klass)
{
	GApplicationClass *application_class = G_APPLICATION_CLASS(klass);

	application_class->handle_local_options = handle_local_options;
	application_class->startup = launcher_application_startup;
	application_class->activate = launcher_application_activate;
}

static void launcher_application_init(LauncherApplication *self)
{
	self->grid_columns = DEFAULT_GRID_SIZE;
	self->grid_rows = DEFAULT_GRID_SIZE;
	/* GApplication would not translate the descriptions itself. */
	for (const GOptionEntry *p = options; p->long_name != NULL; p++)
		g_application_add_main_option(G_APPLICATION(self), p->long_name, p->short_name, (GOptionFlags)p->flags,
		                              p->arg, _(p->description),
		                              p->arg_description != NULL ? _(p->arg_description) : NULL);
}

LauncherApplication *launcher_application_new(void)
{
	return g_object_new(LAUNCHER_TYPE_APPLICATION, "application-id", "io.github.glnch", NULL);
}
