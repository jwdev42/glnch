/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "application.h"
#include "common/i18n.h"

#include <locale.h>

int main(int argc, char **argv)
{
	/* GTK does this too, but only after the first messages may have been logged. */
	if (setlocale(LC_ALL, "") == NULL)
		g_printerr("glnch: the configured locale is not available\n");

	i18n_init();

	/* Must precede the initialisation of GTK. */
	gdk_set_allowed_backends("wayland");

	g_autoptr(LauncherApplication) application = launcher_application_new();
	return g_application_run(G_APPLICATION(application), argc, argv);
}
