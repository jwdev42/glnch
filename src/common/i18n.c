/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "common/i18n.h"

#include <glib.h>
#include <glib/gi18n.h>
#include <string.h>

void i18n_init(void)
{
	/* GTK needs UTF-8, whatever the encoding of the locale is. */
	if (bindtextdomain(GETTEXT_PACKAGE, GLNCH_LOCALE_DIR) == NULL ||
	    bind_textdomain_codeset(GETTEXT_PACKAGE, "UTF-8") == NULL || textdomain(GETTEXT_PACKAGE) == NULL)
		g_warning("Cannot set up translations");
}

/* gettext("") returns the header of the catalogue instead of an empty string. */
const char *i18n_translate_foreign(const char *domain, const char *text)
{
	g_return_val_if_fail(domain != NULL && text != NULL, text);

	/* gettext would follow a path to any file on the disk, and trust that file. */
	if (*domain == '\0' || strchr(domain, '/') != NULL || *text == '\0')
		return text;
	bind_textdomain_codeset(domain, "UTF-8");
	/* Not g_dgettext(), which gives up if glnch itself is not translated. */
	const char *translation = dgettext(domain, text);
	return g_utf8_validate(translation, -1, NULL) ? translation : text;
}

const char *i18n_translate_menu(const char *name)
{
	g_return_val_if_fail(name != NULL, NULL);

	return *name != '\0' ? g_dpgettext2(GETTEXT_PACKAGE, "menu", name) : name;
}
