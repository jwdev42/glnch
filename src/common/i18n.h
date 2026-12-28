/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

/*
 * Select the message catalogue of glnch. Call this once, after setlocale().
 * Strings in the code are then translated with the macros of glib/gi18n.h.
 */
void i18n_init(void);

/* Translate a string from a desktop file with the catalogue of its application.
 * Returns `text` itself if there is no valid translation. Neither argument has to
 * be trustworthy. */
const char *i18n_translate_foreign(const char *domain, const char *text);

/* Translate a common menu name, or return `name` itself. */
const char *i18n_translate_menu(const char *name);
