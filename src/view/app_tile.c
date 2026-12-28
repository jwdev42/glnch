/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "view/app_tile.h"

#include <glib/gi18n.h>

static const char fallback_icon[] = "application-x-executable";

struct _AppTile {
	GtkBox parent_instance;

	/* Owned by the widget tree. */
	GtkWidget *icon;
	GtkWidget *name;
	GtkWidget *scope;
	GtkWidget *origin;
};

G_DEFINE_FINAL_TYPE(AppTile, app_tile, GTK_TYPE_BOX)

static void app_tile_class_init(AppTileClass *klass)
{
	/* With the name "box", the default theme would add its own margins. */
	gtk_widget_class_set_css_name(GTK_WIDGET_CLASS(klass), "tile");
}

static GtkWidget *append_badge(GtkBox *box)
{
	GtkWidget *badge = gtk_label_new(NULL);

	gtk_widget_add_css_class(badge, "badge");
	gtk_box_append(box, badge);
	return badge;
}

/* One line below the other. style.css sets their sizes and margins. */
static void app_tile_init(AppTile *self)
{
	gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
	gtk_widget_add_css_class(GTK_WIDGET(self), "grid-margin");

	self->icon = gtk_image_new();
	gtk_widget_add_css_class(self->icon, "icon-line");
	gtk_box_append(GTK_BOX(self), self->icon);

	self->name = gtk_label_new(NULL);
	gtk_label_set_ellipsize(GTK_LABEL(self->name), PANGO_ELLIPSIZE_END);
	gtk_widget_add_css_class(self->name, "name-line");
	gtk_box_append(GTK_BOX(self), self->name);

	GtkWidget *tags = g_object_new(GTK_TYPE_BOX, "css-name", "tags", NULL);
	gtk_widget_add_css_class(tags, "tag-line");
	gtk_widget_set_halign(tags, GTK_ALIGN_CENTER);
	self->scope = append_badge(GTK_BOX(tags));
	self->origin = append_badge(GTK_BOX(tags));
	gtk_box_append(GTK_BOX(self), tags);
}

GtkWidget *app_tile_new(void)
{
	return g_object_new(APP_TYPE_TILE, NULL);
}

/* Replaces all classes, as the tile may have shown another application before. */
static void set_badge(GtkWidget *badge, const char *text, const char *tooltip, const char *css_class)
{
	const char *classes[] = { "badge", css_class, NULL };

	gtk_label_set_text(GTK_LABEL(badge), text);
	gtk_widget_set_tooltip_text(badge, tooltip);
	gtk_widget_set_css_classes(badge, classes);
}

/* Listing the fallback as a second name of the themed icon would not do: GTK
 * searches theme by theme, so a generic icon in the active theme would win over
 * the application's own icon in the "hicolor" base theme. */
static void set_icon(AppTile *self, GIcon *icon)
{
	GtkIconTheme *theme = gtk_icon_theme_get_for_display(gtk_widget_get_display(GTK_WIDGET(self)));

	if (icon != NULL && gtk_icon_theme_has_gicon(theme, icon))
		gtk_image_set_from_gicon(GTK_IMAGE(self->icon), icon);
	else
		gtk_image_set_from_icon_name(GTK_IMAGE(self->icon), fallback_icon);
}

void app_tile_set_item(AppTile *self, AppItem *item)
{
	g_return_if_fail(APP_IS_TILE(self) && APP_IS_ITEM(item));

	const char *name = app_item_get_name(item);
	const char *description = app_item_get_description(item);
	g_autofree char *tooltip = description != NULL ? g_strdup_printf("%s\n%s", name, description) : NULL;

	set_icon(self, app_item_get_icon(item));
	gtk_label_set_text(GTK_LABEL(self->name), name);
	gtk_widget_set_tooltip_text(GTK_WIDGET(self), tooltip != NULL ? tooltip : name);

	if (app_item_is_user(item))
		set_badge(self->scope, _("User"), _("Installed for the current user only"), "tag-user");
	else
		set_badge(self->scope, _("Global"), _("Installed for all users"), "tag-global");
	if (app_item_is_flatpak(item))
		set_badge(self->origin, _("Flatpak"), _("Installed through Flatpak"), "tag-flatpak");
	else
		set_badge(self->origin, _("Native"), _("Installed natively"), "tag-native");
}
