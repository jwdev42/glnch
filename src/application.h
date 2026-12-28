/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <gtk/gtk.h>

#define LAUNCHER_TYPE_APPLICATION (launcher_application_get_type())
G_DECLARE_FINAL_TYPE(LauncherApplication, launcher_application, LAUNCHER, APPLICATION, GtkApplication)

LauncherApplication *launcher_application_new(void);
