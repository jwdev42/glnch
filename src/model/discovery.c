/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "model/discovery.h"

#include "model/parse_desktop.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

enum { MAX_DEPTH = 16, MAX_THREADS = 8 };

/* For each root. Far more than any real one has, but links could lead anywhere,
 * and there can be endless ways through links to each other. */
enum { MAX_DIRECTORIES = 4096, MAX_FILES = 65536 };

static const char suffix[] = ".desktop";

/* A file to parse. Each one is touched by a single pool thread, which fills in
 * the result fields; the pool's shutdown publishes them to the scanning thread. */
typedef struct {
	const DataRoot *root;
	size_t root_index;
	char *path;
	char *id;
	ParseResult result;
	DesktopEntry *entry;
} Candidate;

/* The chain of directories being walked, used to detect symlink loops. */
typedef struct Ancestor Ancestor;
struct Ancestor {
	const Ancestor *parent;
	dev_t device;
	ino_t inode;
	uint32_t depth;
};

typedef struct {
	const DataRoot *root;
	size_t root_index;
	GPtrArray *candidates;
	uint32_t n_directories;
	uint32_t n_files;
	bool is_cut_short; /* one of the limits was reached */
} Walk;

static void candidate_free(Candidate *candidate)
{
	g_free(candidate->path);
	g_free(candidate->id);
	g_clear_object(&candidate->entry);
	g_free(candidate);
}

static bool is_loop(const Ancestor *ancestor, const struct stat *st)
{
	for (; ancestor != NULL; ancestor = ancestor->parent) {
		if (ancestor->device == st->st_dev && ancestor->inode == st->st_ino)
			return true;
	}
	return false;
}

/* `prefix` is the part of the desktop file ID contributed by parent directories. */
static void walk_directory(Walk *walk, const char *path, const char *prefix,
                           const Ancestor *parent)
{
	struct stat st;

	if (walk->n_directories >= MAX_DIRECTORIES) {
		walk->is_cut_short = true;
		return;
	}
	int fd = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NONBLOCK);
	if (fd < 0) {
		/* Links are followed without knowing whether they lead to a directory. */
		if (errno != ENOTDIR && errno != ENOENT)
			g_warning("Cannot open directory %s: %s", path, g_strerror(errno));
		return;
	}
	DIR *directory = NULL;
	if (fstat(fd, &st) != 0 || (directory = fdopendir(fd)) == NULL) {
		g_warning("Cannot read directory %s: %s", path, g_strerror(errno));
		close(fd);
		return;
	}

	Ancestor self = {
		.parent = parent,
		.device = st.st_dev,
		.inode = st.st_ino,
		.depth = parent != NULL ? parent->depth + 1 : 0,
	};
	if (is_loop(parent, &st) || self.depth > MAX_DEPTH) {
		g_info("Not descending into %s: loop or too deep", path);
		goto cleanup;
	}
	walk->n_directories++;

	for (;;) {
		errno = 0;
		const struct dirent *item = readdir(directory);
		if (item == NULL) {
			if (errno != 0)
				g_warning("Cannot read directory %s: %s", path, g_strerror(errno));
			break;
		}
		const char *name = item->d_name;
		if (g_str_equal(name, ".") || g_str_equal(name, ".."))
			continue;

		if (item->d_type != DT_DIR && g_str_has_suffix(name, suffix)) {
			if (walk->n_files >= MAX_FILES) {
				walk->is_cut_short = true;
				break;
			}
			walk->n_files++;
			Candidate *candidate = g_new0(Candidate, 1);
			candidate->root = walk->root;
			candidate->root_index = walk->root_index;
			candidate->path = g_build_filename(path, name, NULL);
			candidate->id = g_strconcat(prefix, name, NULL);
			g_ptr_array_add(walk->candidates, candidate);
		} else if (walk->root->legacy) {
			continue;
		} else if (item->d_type == DT_DIR || item->d_type == DT_LNK || item->d_type == DT_UNKNOWN) {
			g_autofree char *child_path = g_build_filename(path, name, NULL);
			g_autofree char *child_prefix = g_strconcat(prefix, name, "-", NULL);
			walk_directory(walk, child_path, child_prefix, &self);
		}
	}

cleanup:
	closedir(directory);
}

static void parse_candidate(gpointer data, gpointer user_data)
{
	Candidate *candidate = data;
	g_autoptr(GError) error = NULL;
	(void)user_data;

	candidate->result = parse_desktop_file(candidate->path, candidate->id, candidate->root,
	                                       &candidate->entry, &error);
	if (candidate->result == PARSE_FAILED)
		g_warning("Skipping %s: %s", candidate->path, error->message);
}

static void parse_all(const GPtrArray *candidates)
{
	g_autoptr(GError) error = NULL;
	int32_t n_threads = (int32_t)MIN(g_get_num_processors(), (guint)MAX_THREADS);
	GThreadPool *pool = g_thread_pool_new(parse_candidate, NULL, n_threads, FALSE, &error);

	if (pool == NULL) {
		g_warning("Parsing in a single thread: %s", error->message);
		for (size_t i = 0; i < candidates->len; i++)
			parse_candidate(g_ptr_array_index(candidates, i), NULL);
		return;
	}
	/* A push always queues the item. Failing to start another thread is
	 * harmless as long as one is running, and GLib reports the rest. */
	for (size_t i = 0; i < candidates->len; i++) {
		g_autoptr(GError) push_error = NULL;
		if (!g_thread_pool_push(pool, g_ptr_array_index(candidates, i), &push_error))
			g_warning("Cannot start a parser thread: %s", push_error->message);
	}
	g_thread_pool_free(pool, FALSE, TRUE);
}

/* "a-b.desktop" and "a/b.desktop" share an ID. Do not let the order of readdir()
 * decide between them. */
static gint compare_paths(gconstpointer a, gconstpointer b)
{
	const Candidate *x = a, *y = b;
	return strcmp(x->path, y->path);
}

/* Hidden applications have no entry. */
static void entry_free(gpointer entry)
{
	if (entry != NULL)
		g_object_unref(entry);
}

GPtrArray *discovery_scan(const GPtrArray *roots)
{
	g_return_val_if_fail(roots != NULL, NULL);

	int64_t start = g_get_monotonic_time();
	g_autoptr(GPtrArray) candidates = g_ptr_array_new_with_free_func((GDestroyNotify)candidate_free);
	GPtrArray *tables = g_ptr_array_new_with_free_func((GDestroyNotify)g_hash_table_unref);

	for (size_t i = 0; i < roots->len; i++) {
		const DataRoot *root = g_ptr_array_index(roots, i);
		Walk walk = { .root = root, .root_index = i, .candidates = candidates };
		walk_directory(&walk, root->path, root->prefix != NULL ? root->prefix : "", NULL);
		if (walk.is_cut_short)
			g_warning("Searched only a part of %s, it has too many directories or files", root->path);
		g_ptr_array_add(tables, g_hash_table_new_full(g_str_hash, g_str_equal, g_free, entry_free));
	}
	parse_all(candidates);
	g_ptr_array_sort_values(candidates, compare_paths);

	for (size_t i = 0; i < candidates->len; i++) {
		Candidate *candidate = g_ptr_array_index(candidates, i);
		GHashTable *table = g_ptr_array_index(tables, candidate->root_index);
		if (candidate->result == PARSE_FAILED)
			continue;
		if (g_hash_table_contains(table, candidate->id)) {
			g_debug("%s: another file has the same ID", candidate->path);
			continue;
		}
		g_hash_table_insert(table, g_steal_pointer(&candidate->id), g_steal_pointer(&candidate->entry));
	}

	g_debug("Read %u files within %.2f ms", candidates->len,
	        (double)(g_get_monotonic_time() - start) / 1000.0);
	return tables;
}
