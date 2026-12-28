/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "model/data_dirs.h"

#include <gio/gio.h>

/*
 * Find all applications below the given DataRoots. If several files share a
 * desktop file ID, the one in the earliest root wins. Returns an array of
 * DesktopEntry in no particular order, owned by the caller. Blocks.
 */
GPtrArray *discovery_scan(const GPtrArray *roots);

/* Resolve the XDG directories and scan them in a background thread. */
void discovery_run_async(GCancellable *cancellable, GAsyncReadyCallback callback,
                         gpointer user_data);

/*
 * Returns the entries as discovery_scan() does, or NULL if cancelled. `*problem`
 * may be set in either case, see data_dirs_resolve().
 */
GPtrArray *discovery_run_finish(GAsyncResult *result, GError **problem);
