/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "common/log.h"

#include <errno.h>
#include <gio/gio.h>
#include <glib/gi18n.h>
#include <glib/gstdio.h>
#include <stdio.h>
#include <unistd.h>

static const struct {
	const char *name;
	GLogLevelFlags level;
} level_names[] = {
	{ "error", G_LOG_LEVEL_ERROR },
	{ "critical", G_LOG_LEVEL_CRITICAL },
	{ "warning", G_LOG_LEVEL_WARNING },
	{ "message", G_LOG_LEVEL_MESSAGE },
	{ "info", G_LOG_LEVEL_INFO },
	{ "debug", G_LOG_LEVEL_DEBUG },
};

typedef struct {
	FILE *stream;
	GLogLevelFlags level;
	bool use_color;
} LogSink;

/* Lives as long as the process: any thread may log until exit. */
static LogSink log_sink;

bool log_parse_level(const char *name, GLogLevelFlags *level)
{
	g_return_val_if_fail(name != NULL && level != NULL, false);

	for (size_t i = 0; i < G_N_ELEMENTS(level_names); i++) {
		if (g_ascii_strcasecmp(name, level_names[i].name) == 0) {
			*level = level_names[i].level;
			return true;
		}
	}
	return false;
}

static GLogWriterOutput write_log(GLogLevelFlags level, const GLogField *fields,
                                  gsize n_fields, gpointer user_data)
{
	const LogSink *sink = user_data;

	/* GLib's level bits grow as severity falls. */
	if ((level & G_LOG_LEVEL_MASK) > sink->level)
		return G_LOG_WRITER_HANDLED;

	g_autofree char *line = g_log_writer_format_fields(level, fields, n_fields, sink->use_color);
	/* One call per line: stdio locks the stream, so threads do not interleave. */
	if (fprintf(sink->stream, "%s\n", line) < 0 || fflush(sink->stream) != 0)
		return G_LOG_WRITER_UNHANDLED;
	return G_LOG_WRITER_HANDLED;
}

bool log_init(const char *path, GLogLevelFlags level, GError **error)
{
	g_return_val_if_fail(log_sink.stream == NULL, false);

	FILE *stream = stderr;
	if (path != NULL) {
		stream = g_fopen(path, "ae");
		if (stream == NULL) {
			int saved_errno = errno;
			g_set_error(error, G_IO_ERROR, g_io_error_from_errno(saved_errno),
			            _("Cannot open log file \"%s\": %s"), path, g_strerror(saved_errno));
			return false;
		}
	}

	log_sink.stream = stream;
	log_sink.level = level;
	log_sink.use_color = path == NULL && g_log_writer_supports_color(STDERR_FILENO);
	g_log_set_writer_func(write_log, &log_sink, NULL);
	return true;
}
