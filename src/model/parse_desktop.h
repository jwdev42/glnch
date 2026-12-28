/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "model/data_dirs.h"

typedef enum {
	PARSE_VISIBLE, /* an application to show */
	PARSE_MASKED,  /* valid, but not to be shown; still overrides its ID */
	PARSE_FAILED,  /* unusable file, treat it as if it did not exist */
} ParseResult;

/*
 * Read a desktop file that belongs to `root`. `*entry` is set only for
 * PARSE_VISIBLE and owned by the caller, `error` only for PARSE_FAILED. An
 * X-Flatpak key in the file makes it a Flatpak, wherever it is. Thread-safe.
 */
ParseResult parse_desktop_file(const char *path, const char *id, const DataRoot *root,
                               DesktopEntry **entry, GError **error);

/*
 * Read a .directory file, which describes a menu. `*name` is set only for
 * PARSE_VISIBLE and owned by the caller. PARSE_MASKED means that the menu is not
 * to be shown. Thread-safe.
 */
ParseResult parse_directory_file(const char *path, char **name, GError **error);

/*
 * Load a desktop file as a key file, keeping only the current locale's
 * translations. Rejects anything but regular files of reasonable size.
 */
GKeyFile *parse_desktop_load(const char *path, GError **error);
