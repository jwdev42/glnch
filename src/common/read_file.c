/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "common/read_file.h"

#include <errno.h>
#include <fcntl.h>
#include <glib/gi18n.h>
#include <stdint.h>
#include <sys/stat.h>
#include <unistd.h>

static void set_errno_error(GError **error, const char *action, int errnum)
{
	g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errnum), "%s: %s", action,
	            g_strerror(errnum));
}

bool read_file(const char *path, size_t max_size, char **data, size_t *length, GError **error)
{
	g_return_val_if_fail(path != NULL && data != NULL && length != NULL, false);

	bool ok = false;
	char *buffer = NULL;
	struct stat st;

	/* O_NONBLOCK: opening a FIFO must not wait for a writer. */
	int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);
	if (fd < 0) {
		set_errno_error(error, _("Cannot open file"), errno);
		return false;
	}
	if (fstat(fd, &st) != 0) {
		set_errno_error(error, _("Cannot inspect file"), errno);
		goto cleanup;
	}
	if (!S_ISREG(st.st_mode)) {
		g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_NOT_REGULAR_FILE, _("Not a regular file"));
		goto cleanup;
	}
	if (st.st_size < 0 || (uintmax_t)st.st_size > max_size) {
		g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, _("File is too large"));
		goto cleanup;
	}

	size_t size = (size_t)st.st_size;
	size_t used = 0;
	buffer = g_malloc(size + 1);
	while (used < size) {
		ssize_t n = read(fd, buffer + used, size - used);
		if (n < 0 && errno == EINTR)
			continue;
		if (n < 0) {
			set_errno_error(error, _("Cannot read file"), errno);
			goto cleanup;
		}
		if (n == 0) /* truncated since fstat() */
			break;
		used += (size_t)n;
	}
	buffer[used] = '\0';

	*data = g_steal_pointer(&buffer);
	*length = used;
	ok = true;

cleanup:
	g_free(buffer);
	close(fd);
	return ok;
}
