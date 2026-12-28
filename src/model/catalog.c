/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/catalog.h"

#include "common/xdg_dirs.h"
#include "model/data_dirs.h"
#include "model/menu_build.h"
#include "model/menu_merge.h"
#include "model/menu_parse.h"

typedef struct {
	bool simple;
	/* The environment, copied in the calling thread because getenv() is not safe
	 * while another thread changes it. All but `home` may be NULL. */
	char *home;
	char *data_home;
	char *data_dirs;
	char *config_home;
	char *config_dirs;
	char *menu_prefix;
	GError *problem;
} Job;

static void job_free(Job *job)
{
	g_free(job->home);
	g_free(job->data_home);
	g_free(job->data_dirs);
	g_free(job->config_home);
	g_free(job->config_dirs);
	g_free(job->menu_prefix);
	g_clear_error(&job->problem);
	g_free(job);
}

void catalog_free(Catalog *catalog)
{
	if (catalog == NULL)
		return;
	g_ptr_array_unref(catalog->entries);
	g_ptr_array_unref(catalog->menus);
	g_free(catalog);
}

static Catalog *load(Job *job)
{
	int64_t start = g_get_monotonic_time();
	g_autofree char *invalid = NULL;
	g_autofree char *data_home = xdg_dirs_home("XDG_DATA_HOME", job->data_home, job->home, ".local/share");
	g_autofree char *config_home = xdg_dirs_home("XDG_CONFIG_HOME", job->config_home, job->home, ".config");
	g_auto(GStrv) data_dirs =
		xdg_dirs_list("XDG_DATA_DIRS", job->data_dirs, "/usr/local/share:/usr/share", &invalid);
	g_auto(GStrv) config_dirs = xdg_dirs_list("XDG_CONFIG_DIRS", job->config_dirs, "/etc/xdg", NULL);

	g_auto(GStrv) all_data = xdg_dirs_prepend(data_home, (const char *const *)data_dirs);
	g_auto(GStrv) all_config = xdg_dirs_prepend(config_home, (const char *const *)config_dirs);
	g_auto(GStrv) menu_dirs = xdg_dirs_below((const char *const *)all_config, "menus");
	g_auto(GStrv) directory_dirs = xdg_dirs_below((const char *const *)all_data, "desktop-directories");

	g_autoptr(GPtrArray) roots = data_dirs_resolve(job->home, data_home, (const char *const *)data_dirs,
	                                               invalid, &job->problem);
	g_autoptr(GStrvBuilder) app_dirs_builder = g_strv_builder_new();
	for (size_t i = 0; i < roots->len; i++)
		g_strv_builder_add(app_dirs_builder, ((const DataRoot *)g_ptr_array_index(roots, i))->path);
	g_auto(GStrv) app_dirs = g_strv_builder_end(app_dirs_builder);

	static const char *const no_dirs[] = { NULL };
	if (job->simple)
		g_info("Ignoring all menu files");
	const MenuPaths paths = {
		.prefix = job->menu_prefix,
		.menu_dirs = job->simple ? no_dirs : (const char *const *)menu_dirs,
		.app_dirs = (const char *const *)app_dirs,
		.directory_dirs = (const char *const *)directory_dirs,
	};
	g_autoptr(MenuNode) root = menu_merge_load(&paths);

	Catalog *catalog = g_new0(Catalog, 1);
	catalog->menus = menu_build(root, roots, job->home, &catalog->entries);
	g_debug("Found %u applications in %u menus within %.2f ms", catalog->entries->len, catalog->menus->len,
	        (double)(g_get_monotonic_time() - start) / 1000.0);
	return catalog;
}

static void run_job(GTask *task, gpointer source, gpointer task_data, GCancellable *cancellable)
{
	(void)source;
	(void)cancellable;

	g_task_return_pointer(task, load(task_data), (GDestroyNotify)catalog_free);
}

void catalog_load_async(bool simple, GCancellable *cancellable, GAsyncReadyCallback callback,
                        gpointer user_data)
{
	Job *job = g_new0(Job, 1);
	job->simple = simple;
	job->home = g_strdup(g_get_home_dir());
	job->data_home = g_strdup(g_getenv("XDG_DATA_HOME"));
	job->data_dirs = g_strdup(g_getenv("XDG_DATA_DIRS"));
	job->config_home = g_strdup(g_getenv("XDG_CONFIG_HOME"));
	job->config_dirs = g_strdup(g_getenv("XDG_CONFIG_DIRS"));
	job->menu_prefix = g_strdup(g_getenv("XDG_MENU_PREFIX"));
	menu_parse_init();

	g_autoptr(GTask) task = g_task_new(NULL, cancellable, callback, user_data);
	g_task_set_task_data(task, job, (GDestroyNotify)job_free);
	g_task_run_in_thread(task, run_job);
}

Catalog *catalog_load_finish(GAsyncResult *result, GError **problem)
{
	g_return_val_if_fail(g_task_is_valid(result, NULL), NULL);

	GTask *task = G_TASK(result);
	Catalog *catalog = g_task_propagate_pointer(task, problem);
	if (catalog != NULL) {
		Job *job = g_task_get_task_data(task);
		if (job->problem != NULL)
			g_propagate_error(problem, g_steal_pointer(&job->problem));
	}
	return catalog;
}
