/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "model/data_dirs.h"

/*
 * Read all desktop files below the given DataRoots. Returns one GHashTable per
 * root, in the same order, owned by the caller. It maps desktop file IDs to a
 * DesktopEntry, or to NULL if the application must not be shown, not even if
 * another root has a file with the same ID. Blocks.
 */
GPtrArray *discovery_scan(const GPtrArray *roots);
