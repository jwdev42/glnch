/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "application.h"

#include "common/log.h"
#include "model/launch.h"
#include "view/window.h"

#include <stdlib.h>

struct _LauncherApplication {
	GtkApplication parent_instance;
};

G_DEFINE_FINAL_TYPE(LauncherApplication, launcher_application, GTK_TYPE_APPLICATION)

static const GOptionEntry options[] = {
	{ "logfile", 0, 0, G_OPTION_ARG_FILENAME, NULL, "Append log messages to FILE instead of stderr",
	  "FILE" },
	{ "loglevel", 0, 0, G_OPTION_ARG_STRING, NULL,
	  "Least severe level to log: error, critical, warning, message (default), info, debug", "LEVEL" },
	G_OPTION_ENTRY_NULL,
};

/* Returns an exit status, or -1 to go on. */
static gint handle_local_options(GApplication *application, GVariantDict *values)
{
	const char *path = NULL;
	const char *level_name = NULL;
	GLogLevelFlags level = G_LOG_LEVEL_MESSAGE;
	g_autoptr(GError) error = NULL;
	(void)application;

	g_variant_dict_lookup(values, "logfile", "^&ay", &path);
	g_variant_dict_lookup(values, "loglevel", "&s", &level_name);

	if (level_name != NULL && !log_parse_level(level_name, &level)) {
		g_printerr("glnch: unknown log level \"%s\"\n", level_name);
		return EXIT_FAILURE;
	}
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

static void launcher_application_activate(GApplication *application)
{
	GtkWindow *window = gtk_application_get_active_window(GTK_APPLICATION(application));

	/* A second invocation ends up here in the first process. */
	if (window != NULL) {
		gtk_window_present(window);
		return;
	}

	/* The window keeps the list alive. Show it before looking for applications. */
	g_autoptr(AppList) apps = app_list_new();
	gtk_window_present(GTK_WINDOW(launcher_window_new(GTK_APPLICATION(application), apps)));
	app_list_load(apps);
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
	g_application_add_main_option_entries(G_APPLICATION(self), options);
}

LauncherApplication *launcher_application_new(void)
{
	return g_object_new(LAUNCHER_TYPE_APPLICATION, "application-id", "io.github.glnch", NULL);
}
