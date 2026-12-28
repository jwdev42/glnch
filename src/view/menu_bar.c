/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "view/category_bar.h"

struct _CategoryBar {
	GtkBox parent_instance;

	AppList *apps;

	/* Owned by the widget tree. */
	GtkWidget *all;     /* the virtual category that turns the filter off */
	GPtrArray *toggles; /* the real ones, indexed by category */

	bool combine; /* whether Shift was held when the current click began */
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
	gtk_widget_add_css_class(GTK_WIDGET(self), "categories");
	self->toggles = g_ptr_array_new();
}

static void show_selected(CategoryBar *self)
{
	CategoryMask selected = app_list_get_categories(self->apps);

	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(self->all), selected == 0);
	for (size_t i = 0; i < self->toggles->len; i++)
		gtk_toggle_button_set_active(g_ptr_array_index(self->toggles, i),
		                             (selected & category_bit(i)) != 0);
}

/* Empty for the "All" button. */
static CategoryMask category_of(const CategoryBar *self, const GtkWidget *toggle)
{
	guint index = 0;

	return g_ptr_array_find(self->toggles, toggle, &index) ? category_bit(index) : 0;
}

static void on_category_clicked(CategoryBar *self, GtkWidget *toggle)
{
	app_list_pick_category(self->apps, category_of(self, toggle), self->combine);
	self->combine = false;
	/* The button has flipped itself, even if the selection did not change. */
	show_selected(self);
}

/* The "clicked" signal does not tell about modifiers, so note them beforehand. */
static void on_pressed(GtkGestureClick *gesture, gint n_press, gdouble x, gdouble y, gpointer user_data)
{
	CategoryBar *self = user_data;
	GdkModifierType modifiers =
		gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(gesture));
	(void)n_press;
	(void)x;
	(void)y;

	self->combine = (modifiers & GDK_SHIFT_MASK) != 0;
}

/* Buttons ignore Space and Enter while Shift is held, so do their work here. */
static gboolean on_key(CategoryBar *self, guint key, guint code, GdkModifierType modifiers)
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
	app_list_pick_category(self->apps, category_of(self, focus), true);
	return GDK_EVENT_STOP;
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
	GtkWidget *every = gtk_toggle_button_new_with_label("Every");

	gtk_widget_add_css_class(box, "linked");
	gtk_box_set_homogeneous(GTK_BOX(box), TRUE);
	gtk_widget_set_tooltip_text(any, "Show applications in any selected category");
	gtk_widget_set_tooltip_text(every, "Show applications in every selected category");
	gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(every), GTK_TOGGLE_BUTTON(any));
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(any), TRUE);
	g_signal_connect_object(every, "toggled", G_CALLBACK(on_match_all_toggled), self, G_CONNECT_SWAPPED);
	gtk_box_append(GTK_BOX(box), any);
	gtk_box_append(GTK_BOX(box), every);
	return box;
}

static GtkWidget *append_category(CategoryBar *self, GtkBox *list, const char *label)
{
	GtkWidget *toggle = gtk_toggle_button_new_with_label(label);

	gtk_widget_add_css_class(toggle, "flat");
	gtk_widget_set_halign(gtk_button_get_child(GTK_BUTTON(toggle)), GTK_ALIGN_START);
	g_signal_connect_object(toggle, "clicked", G_CALLBACK(on_category_clicked), self, G_CONNECT_SWAPPED);
	gtk_box_append(list, toggle);
	return toggle;
}

static GtkWidget *create_list(CategoryBar *self)
{
	GtkWidget *list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_add_css_class(list, "category-list");

	self->all = append_category(self, GTK_BOX(list), "All");
	for (size_t i = 0; i < category_count(); i++) {
		GtkWidget *toggle = append_category(self, GTK_BOX(list), category_label(i));
		gtk_widget_set_tooltip_text(toggle, "Shift+click to combine categories");
		g_ptr_array_add(self->toggles, toggle);
	}

	/* Capture phase: both have to run before the buttons react. */
	GtkGesture *click = gtk_gesture_click_new();
	gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click), GTK_PHASE_CAPTURE);
	g_signal_connect_object(click, "pressed", G_CALLBACK(on_pressed), self, G_CONNECT_DEFAULT);
	gtk_widget_add_controller(list, GTK_EVENT_CONTROLLER(click));

	GtkEventController *keys = gtk_event_controller_key_new();
	gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
	g_signal_connect_object(keys, "key-pressed", G_CALLBACK(on_key), self, G_CONNECT_SWAPPED);
	gtk_widget_add_controller(list, keys);
	return list;
}

GtkWidget *category_bar_new(AppList *apps)
{
	g_return_val_if_fail(APP_IS_LIST(apps), NULL);

	CategoryBar *self = g_object_new(CATEGORY_TYPE_BAR, NULL);
	self->apps = g_object_ref(apps);
	gtk_box_append(GTK_BOX(self), create_mode_switch(self));

	GtkWidget *scroller = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), create_list(self));
	gtk_widget_set_vexpand(scroller, TRUE);
	gtk_box_append(GTK_BOX(self), scroller);

	g_signal_connect_object(apps, "notify::available-categories", G_CALLBACK(show_available), self,
	                        G_CONNECT_SWAPPED);
	g_signal_connect_object(apps, "notify::selected-categories", G_CALLBACK(show_selected), self,
	                        G_CONNECT_SWAPPED);
	show_available(self);
	show_selected(self);
	return GTK_WIDGET(self);
}
