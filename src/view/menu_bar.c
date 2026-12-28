/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "view/menu_bar.h"

#include <glib/gi18n.h>

struct _MenuBar {
	GtkBox parent_instance;

	AppList *apps;

	/* Owned by the widget tree. */
	GtkWidget *list;
	GtkWidget *all;     /* shows all applications */
	GPtrArray *toggles; /* the others, in the order of app_list_get_menus() */

	bool combine; /* whether Shift was held when the current click began */
};

G_DEFINE_FINAL_TYPE(MenuBar, menu_bar, GTK_TYPE_BOX)

static void menu_bar_dispose(GObject *object)
{
	MenuBar *self = MENU_BAR(object);

	g_clear_object(&self->apps);
	g_clear_pointer(&self->toggles, g_ptr_array_unref);
	G_OBJECT_CLASS(menu_bar_parent_class)->dispose(object);
}

static void menu_bar_class_init(MenuBarClass *klass)
{
	G_OBJECT_CLASS(klass)->dispose = menu_bar_dispose;
}

static void menu_bar_init(MenuBar *self)
{
	gtk_orientable_set_orientation(GTK_ORIENTABLE(self), GTK_ORIENTATION_VERTICAL);
	gtk_widget_add_css_class(GTK_WIDGET(self), "menus");
	/* The labels expand within the bar, but the bar must not take space from the grid. */
	gtk_widget_set_hexpand(GTK_WIDGET(self), FALSE);
	self->toggles = g_ptr_array_new();
}

static void show_selected(MenuBar *self)
{
	GListModel *menus = app_list_get_menus(self->apps);

	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(self->all), app_list_is_selected(self->apps, NULL));
	for (guint i = 0; i < self->toggles->len; i++) {
		g_autoptr(AppMenu) menu = g_list_model_get_item(menus, i);
		gtk_toggle_button_set_active(g_ptr_array_index(self->toggles, i),
		                             app_list_is_selected(self->apps, menu));
	}
}

/* Returns a new reference, or NULL for the "All" button. */
static AppMenu *menu_of(const MenuBar *self, const GtkWidget *toggle)
{
	guint index = 0;

	return g_ptr_array_find(self->toggles, toggle, &index)
		? g_list_model_get_item(app_list_get_menus(self->apps), index)
		: NULL;
}

static void on_menu_clicked(MenuBar *self, GtkWidget *toggle)
{
	g_autoptr(AppMenu) menu = menu_of(self, toggle);

	app_list_pick_menu(self->apps, menu, self->combine);
	self->combine = false;
	/* The button has flipped itself, even if the selection did not change. */
	show_selected(self);
}

/* The "clicked" signal does not tell about modifiers, so note them beforehand. */
static void on_pressed(GtkGestureClick *gesture, gint n_press, gdouble x, gdouble y, gpointer user_data)
{
	MenuBar *self = user_data;
	GdkModifierType modifiers =
		gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(gesture));
	(void)n_press;
	(void)x;
	(void)y;

	self->combine = (modifiers & GDK_SHIFT_MASK) != 0;
}

/* Buttons ignore Space and Enter while Shift is held, so do their work here. */
static gboolean on_key(MenuBar *self, guint key, guint code, GdkModifierType modifiers)
{
	(void)code;

	/* Left over if the pointer was dragged off the button. */
	self->combine = false;

	if ((modifiers & GDK_SHIFT_MASK) == 0)
		return GDK_EVENT_PROPAGATE;
	if (key != GDK_KEY_space && key != GDK_KEY_KP_Space && key != GDK_KEY_Return &&
	    key != GDK_KEY_ISO_Enter && key != GDK_KEY_KP_Enter)
		return GDK_EVENT_PROPAGATE;

	GtkWidget *focus = gtk_root_get_focus(gtk_widget_get_root(GTK_WIDGET(self)));
	g_autoptr(AppMenu) menu = menu_of(self, focus);
	app_list_pick_menu(self->apps, menu, true);
	return GDK_EVENT_STOP;
}

static void on_match_all_toggled(MenuBar *self, GtkToggleButton *button)
{
	app_list_set_match_all(self->apps, gtk_toggle_button_get_active(button));
}

static GtkWidget *create_mode_switch(MenuBar *self)
{
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	/* Union and intersection, the same in every language. */
	GtkWidget *any = gtk_toggle_button_new_with_label("∪");
	GtkWidget *every = gtk_toggle_button_new_with_label("∩");
	const char *any_text = _("Show applications in any selected menu");
	const char *every_text = _("Show applications in every selected menu");

	gtk_widget_add_css_class(box, "linked");
	gtk_box_set_homogeneous(GTK_BOX(box), TRUE);
	gtk_widget_set_tooltip_text(any, any_text);
	gtk_widget_set_tooltip_text(every, every_text);
	/* Screen readers may not know how to read the symbols. */
	gtk_accessible_update_property(GTK_ACCESSIBLE(any), GTK_ACCESSIBLE_PROPERTY_LABEL, any_text, -1);
	gtk_accessible_update_property(GTK_ACCESSIBLE(every), GTK_ACCESSIBLE_PROPERTY_LABEL, every_text, -1);
	gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(every), GTK_TOGGLE_BUTTON(any));
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(any), TRUE);
	g_signal_connect_object(every, "toggled", G_CALLBACK(on_match_all_toggled), self, G_CONNECT_SWAPPED);
	gtk_box_append(GTK_BOX(box), any);
	gtk_box_append(GTK_BOX(box), every);
	return box;
}

static GtkWidget *append_toggle(MenuBar *self, const char *name, uint32_t depth)
{
	GtkWidget *toggle = gtk_toggle_button_new();
	GtkWidget *content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	GtkWidget *label = gtk_label_new(name);

	/* The style sheet decides how wide one level is. */
	for (uint32_t i = 0; i < depth; i++) {
		GtkWidget *level = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
		gtk_widget_add_css_class(level, "menu-level");
		gtk_box_append(GTK_BOX(content), level);
	}
	/* A long name must not take space away from the grid, so ask for little
	 * and take what is there. */
	gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
	gtk_label_set_max_width_chars(GTK_LABEL(label), 1);
	gtk_label_set_xalign(GTK_LABEL(label), 0);
	gtk_widget_set_hexpand(label, TRUE);
	gtk_box_append(GTK_BOX(content), label);

	gtk_button_set_child(GTK_BUTTON(toggle), content);
	gtk_accessible_update_property(GTK_ACCESSIBLE(toggle), GTK_ACCESSIBLE_PROPERTY_LABEL, name, -1);
	gtk_widget_add_css_class(toggle, "flat");
	g_signal_connect_object(toggle, "clicked", G_CALLBACK(on_menu_clicked), self, G_CONNECT_SWAPPED);
	gtk_box_append(GTK_BOX(self->list), toggle);
	return toggle;
}

static void show_menus(MenuBar *self)
{
	GListModel *menus = app_list_get_menus(self->apps);

	for (size_t i = 0; i < self->toggles->len; i++)
		gtk_box_remove(GTK_BOX(self->list), g_ptr_array_index(self->toggles, i));
	g_ptr_array_set_size(self->toggles, 0);

	for (guint i = 0; i < g_list_model_get_n_items(menus); i++) {
		g_autoptr(AppMenu) menu = g_list_model_get_item(menus, i);
		const char *name = app_menu_get_name(menu);
		GtkWidget *toggle = append_toggle(self, name, app_menu_get_depth(menu));
		/* The name comes first, as it may be cut off in the button. */
		g_autofree char *tooltip = g_strdup_printf("%s\n%s", name, _("Shift+click to combine menus"));
		gtk_widget_set_tooltip_text(toggle, tooltip);
		g_ptr_array_add(self->toggles, toggle);
	}
	show_selected(self);
}

static GtkWidget *create_list(MenuBar *self)
{
	self->list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_add_css_class(self->list, "menu-list");
	self->all = append_toggle(self, _("All"), 0);

	/* Capture phase: both have to run before the buttons react. */
	GtkGesture *click = gtk_gesture_click_new();
	gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click), GTK_PHASE_CAPTURE);
	g_signal_connect_object(click, "pressed", G_CALLBACK(on_pressed), self, G_CONNECT_DEFAULT);
	gtk_widget_add_controller(self->list, GTK_EVENT_CONTROLLER(click));

	GtkEventController *keys = gtk_event_controller_key_new();
	gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
	g_signal_connect_object(keys, "key-pressed", G_CALLBACK(on_key), self, G_CONNECT_SWAPPED);
	gtk_widget_add_controller(self->list, keys);
	return self->list;
}

GtkWidget *menu_bar_new(AppList *apps)
{
	g_return_val_if_fail(APP_IS_LIST(apps), NULL);

	MenuBar *self = g_object_new(MENU_TYPE_BAR, NULL);
	self->apps = g_object_ref(apps);
	gtk_box_append(GTK_BOX(self), create_mode_switch(self));

	GtkWidget *scroller = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), create_list(self));
	gtk_widget_set_vexpand(scroller, TRUE);
	gtk_box_append(GTK_BOX(self), scroller);

	g_signal_connect_object(app_list_get_menus(apps), "items-changed", G_CALLBACK(show_menus), self,
	                        G_CONNECT_SWAPPED);
	g_signal_connect_object(apps, "selection-changed", G_CALLBACK(show_selected), self, G_CONNECT_SWAPPED);
	show_menus(self);
	return GTK_WIDGET(self);
}
