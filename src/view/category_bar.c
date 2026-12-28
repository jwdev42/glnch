/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "view/category_bar.h"

struct _CategoryBar {
	GtkBox parent_instance;

	AppList *apps;
	GPtrArray *toggles; /* indexed by category, widgets owned by the tree */
};

G_DEFINE_FINAL_TYPE(CategoryBar, category_bar, GTK_TYPE_BOX)

static void category_bar_dispose(GObject *object)
{
	CategoryBar *self = CATEGORY_BAR(object);

	g_clear_object(&self->apps);
	g_clear_pointer(&self->toggles, g_ptr_array_unref);
	G_OBJECT_CLASS(category_bar_parent_class)->dispose(object);
}

static void category_bar_class_init(CategoryBarClass *klass)
{
	G_OBJECT_CLASS(klass)->dispose = category_bar_dispose;
}

static void category_bar_init(CategoryBar *self)
{
	gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
	gtk_box_set_spacing(GTK_BOX(self), 8);
	gtk_widget_add_css_class(GTK_WIDGET(self), "categories");
	self->toggles = g_ptr_array_new();
}

static void on_category_toggled(CategoryBar *self)
{
	CategoryMask mask = 0;

	for (size_t i = 0; i < self->toggles->len; i++) {
		if (gtk_toggle_button_get_active(g_ptr_array_index(self->toggles, i)))
			mask |= category_bit(i);
	}
	app_list_set_categories(self->apps, mask);
}

static void on_match_all_toggled(CategoryBar *self, GtkToggleButton *button)
{
	app_list_set_match_all(self->apps, gtk_toggle_button_get_active(button));
}

static void show_available(CategoryBar *self)
{
	CategoryMask available = app_list_get_available_categories(self->apps);

	for (size_t i = 0; i < self->toggles->len; i++)
		gtk_widget_set_visible(g_ptr_array_index(self->toggles, i), (available & category_bit(i)) != 0);
}

static GtkWidget *create_mode_switch(CategoryBar *self)
{
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	GtkWidget *any = gtk_toggle_button_new_with_label("Any");
	GtkWidget *all = gtk_toggle_button_new_with_label("All");

	gtk_widget_add_css_class(box, "linked");
	gtk_box_set_homogeneous(GTK_BOX(box), TRUE);
	gtk_widget_set_tooltip_text(any, "Show applications in any selected category");
	gtk_widget_set_tooltip_text(all, "Show applications in all selected categories");
	gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(all), GTK_TOGGLE_BUTTON(any));
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(any), TRUE);
	g_signal_connect_object(all, "toggled", G_CALLBACK(on_match_all_toggled), self, G_CONNECT_SWAPPED);
	gtk_box_append(GTK_BOX(box), any);
	gtk_box_append(GTK_BOX(box), all);
	return box;
}

GtkWidget *category_bar_new(AppList *apps)
{
	g_return_val_if_fail(APP_IS_LIST(apps), NULL);

	CategoryBar *self = g_object_new(CATEGORY_TYPE_BAR, NULL);
	self->apps = g_object_ref(apps);
	gtk_box_append(GTK_BOX(self), create_mode_switch(self));

	GtkWidget *list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	for (size_t i = 0; i < category_count(); i++) {
		GtkWidget *toggle = gtk_toggle_button_new_with_label(category_label(i));
		gtk_widget_add_css_class(toggle, "flat");
		gtk_widget_set_halign(gtk_button_get_child(GTK_BUTTON(toggle)), GTK_ALIGN_START);
		g_signal_connect_object(toggle, "toggled", G_CALLBACK(on_category_toggled), self,
		                        G_CONNECT_SWAPPED);
		g_ptr_array_add(self->toggles, toggle);
		gtk_box_append(GTK_BOX(list), toggle);
	}

	GtkWidget *scroller = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);
	gtk_widget_set_vexpand(scroller, TRUE);
	gtk_box_append(GTK_BOX(self), scroller);

	g_signal_connect_object(apps, "notify::available-categories", G_CALLBACK(show_available), self,
	                        G_CONNECT_SWAPPED);
	show_available(self);
	return GTK_WIDGET(self);
}
