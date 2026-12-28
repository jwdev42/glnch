/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "model/desktop_entry.h"

#include <gio/gio.h>

/*
 * Set the directory in which applications start, unless their desktop file names
 * one. This is the working directory of the whole process, because GLib offers
 * no other way to pass it on. Leaves it unchanged on failure.
 */
bool launch_set_directory(const char *path, GError **error);

/*
 * Start an application. `context` may be NULL. Completion means that the
 * application was started, or that the attempt failed.
 */
void launch_entry_async(DesktopEntry *entry, GAppLaunchContext *context,
                        GCancellable *cancellable, GAsyncReadyCallback callback,
                        gpointer user_data);
bool launch_entry_finish(GAsyncResult *result, GError **error);

/*
 * Prefix the Exec value of a desktop file so that it runs inside `terminal`, a
 * command line such as "kitty --single-instance". The result is an Exec value
 * again, with the original field codes intact.
 */
char *launch_terminal_exec(const char *terminal, const char *exec, GError **error);
