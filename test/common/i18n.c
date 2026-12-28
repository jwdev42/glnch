/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "common/i18n.h"

#include "model/parse_desktop.h"
#include "support.h"

#include <libintl.h>
#include <locale.h>

static void translates_menu_names(void **state)
{
	(void)state;
	assert_string_equal(i18n_translate_menu("Games"), "Spiele");
	assert_string_equal(i18n_translate_menu("Unknown"), "Unknown");
	assert_string_equal(i18n_translate_menu(""), "");
}

static void translates_foreign_strings(void **state)
{
	(void)state;
	/* Any domain will do, so take our own. */
	assert_string_equal(i18n_translate_foreign(GETTEXT_PACKAGE, "No applications found"),
	                    "Keine Anwendungen gefunden");
	assert_string_equal(i18n_translate_foreign("no-such-domain", "Text"), "Text");
	assert_string_equal(i18n_translate_foreign(GETTEXT_PACKAGE, ""), "");
}

/* The domain comes from files that anybody may have written. */
static void refuses_domains_with_a_path(void **state)
{
	/* From the system's catalogues up to the root, and down to our own. */
	static const char domain[] = "../../../../../../../../.." TEST_DATA_DIR
		"/../../build/locale/de/LC_MESSAGES/glnch";
	(void)state;

	assert_string_equal(i18n_translate_foreign(domain, "No applications found"), "No applications found");
}

static void refuses_invalid_translations(void **state)
{
	/* A catalogue as described in the gettext manual: header, table of the
	 * original strings, table of the translations. Then "", "Text", their
	 * translations, each with its length. */
	enum { STRINGS = 7 + 4 + 4 };
	static const char strings[] = "\0Text\0Content-Type: text/plain; charset=UTF-8\n\0a\xff\xfe";
	static const uint32_t start = STRINGS * sizeof(uint32_t);
	const uint32_t header[STRINGS] = {
		0x950412de, 0, 2, 7 * 4, 11 * 4, 0, start,
		0, start, 4, start + 1,
		40, start + 6, 3, start + 47,
	};
	g_autofree char *directory = g_build_filename(*state, "de", "LC_MESSAGES", NULL);
	g_autofree char *path = g_build_filename(directory, "broken.mo", NULL);
	g_autoptr(GByteArray) data = g_byte_array_new();

	g_byte_array_append(data, (const guint8 *)header, sizeof(header));
	g_byte_array_append(data, (const guint8 *)strings, sizeof(strings));
	assert_int_equal(g_mkdir_with_parents(directory, 0700), 0);
	assert_true(g_file_set_contents(path, (const char *)data->data, data->len, NULL));

	assert_non_null(bindtextdomain("broken", *state));
	/* Make sure that the catalogue itself works. */
	assert_string_equal(dgettext("broken", "Text"), "a\xff\xfe");
	assert_string_equal(i18n_translate_foreign("broken", "Text"), "Text");
}

static void check_directory(const char *directory, const char *text, const char *expected)
{
	g_autofree char *path = g_build_filename(directory, "a.directory", NULL);
	g_autofree char *content = g_strconcat("[Desktop Entry]\nType=Directory\n", text, NULL);
	g_autofree char *name = NULL;

	assert_true(g_file_set_contents(path, content, -1, NULL));
	assert_int_equal(parse_directory_file(path, &name, NULL), PARSE_VISIBLE);
	assert_string_equal(name, expected);
}

static void prefers_the_file_over_catalogues(void **state)
{
	check_directory(*state, "Name=Games\nName[de]=Zocken\n", "Zocken");
	check_directory(*state, "Name=Games\nName[fr]=Jeux\n", "Spiele");
	check_directory(*state, "Name=No applications found\nX-GNOME-Gettext-Domain=glnch\n",
	                "Keine Anwendungen gefunden");
	check_directory(*state, "Name=Own Thing\n", "Own Thing");
}

/* Names of applications are translated only if their own catalogue does it. */
static void leaves_application_names_alone(void **state)
{
	g_autoptr(DataRoot) root = data_root_new("/", SCOPE_USER, ORIGIN_NATIVE);
	g_autofree char *path = g_build_filename(*state, "a.desktop", NULL);
	static const char text[] = "[Desktop Entry]\nType=Application\nExec=sh\nName=Games\nComment=No applications found\n";

	assert_true(g_file_set_contents(path, text, -1, NULL));
	g_autoptr(DesktopEntry) plain = NULL;
	assert_int_equal(parse_desktop_file(path, "a.desktop", root, &plain, NULL), PARSE_VISIBLE);
	assert_string_equal(desktop_entry_get_name(plain), "Games");

	g_autofree char *with_domain = g_strconcat(text, "X-Ubuntu-Gettext-Domain=glnch\n", NULL);
	assert_true(g_file_set_contents(path, with_domain, -1, NULL));
	g_autoptr(DesktopEntry) translated = NULL;
	assert_int_equal(parse_desktop_file(path, "a.desktop", root, &translated, NULL), PARSE_VISIBLE);
	assert_string_equal(desktop_entry_get_comment(translated), "Keine Anwendungen gefunden");
}

int main(void)
{
	/* gettext ignores $LANGUAGE in the C locale, so a real one is needed. */
	g_unsetenv("LC_ALL");
	g_setenv("LANGUAGE", "de", TRUE);
	if (setlocale(LC_ALL, "de_DE.UTF-8") == NULL && setlocale(LC_ALL, "en_US.UTF-8") == NULL) {
		g_print("Skipped, neither de_DE.UTF-8 nor en_US.UTF-8 is installed\n");
		return 0;
	}
	i18n_init();

	const struct CMUnitTest tests[] = {
		cmocka_unit_test(translates_menu_names),
		cmocka_unit_test(translates_foreign_strings),
		cmocka_unit_test(refuses_domains_with_a_path),
		cmocka_unit_test_setup_teardown(refuses_invalid_translations, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(prefers_the_file_over_catalogues, make_directory, remove_directory),
		cmocka_unit_test_setup_teardown(leaves_application_names_alone, make_directory, remove_directory),
	};
	return cmocka_run_group_tests(tests, NULL, NULL);
}
