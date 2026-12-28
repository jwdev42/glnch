/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "model/desktop_entry.h"

typedef enum {
	PARSE_VISIBLE, /* an application to show */
	PARSE_MASKED,  /* valid, but not to be shown; still overrides its ID */
	PARSE_FAILED,  /* unusable file, treat it as if it did not exist */
} ParseResult;

/*
 * Read a desktop file. `*entry` is set only for PARSE_VISIBLE and owned by the
 * caller, `error` only for PARSE_FAILED. An X-Flatpak key in the file turns
 * `origin` into ORIGIN_FLATPAK. Thread-safe.
 */
ParseResult parse_desktop_file(const char *path, const char *id, EntryScope scope,
                               EntryOrigin origin, DesktopEntry **entry, GError **error);

/*
 * Load a desktop file as a key file, keeping only the current locale's
 * translations. Rejects anything but regular files of reasonable size.
 */
GKeyFile *parse_desktop_load(const char *path, GError **error);
