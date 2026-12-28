/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "view/window.h"

#include "view/app_tile.h"
#include "view/category_bar.h"

#include <gtk4-layer-shell.h>

enum { DEFAULT_WIDTH = 980, DEFAULT_HEIGHT = 660, SCREEN_MARGIN = 48 };

static const char page_grid[] = "grid";
static const char page_status[] = "status";

struct _LauncherWindow {
	GtkApplicationWindow parent_instance;

	AppList *apps;
	GtkSingleSelection *selection;

	/* Owned by the widget tree. */
	GtkWidget *search;
	GtkWidget *error_label;
	GtkWidget *stack;
	GtkWidget *status_label;
	GtkWidget *grid;
};

G_DEFINE_FINAL_TYPE(LauncherWindow, launcher_window, GTK_TYPE_APPLICATION_WINDOW)

static void launcher_window_dispose(GObject *object)
{
	LauncherWindow *self = LAUNCHER_WINDOW(object);

	g_clear_object(&self->selection);
	g_clear_object(&self->apps);
	G_OBJECT_CLASS(launcher_window_parent_class)->dispose(object);
}

static void launcher_window_class_init(LauncherWindowClass *klass)
{
	G_OBJECT_CLASS(klass)->dispose = launcher_window_dispose;
}

static void launch_item(LauncherWindow *self, AppItem *item)
{
	GdkDisplay *display = gtk_widget_get_display(GTK_WIDGET(self));
	g_autoptr(GdkAppLaunchContext) context = gdk_display_get_app_launch_context(display);

	/* Get out of the way at once: starting a D-Bus service may take a while.
	 * The window comes back if the launch fails. */
	if (app_list_launch(self->apps, item, G_APP_LAUNCH_CONTEXT(context)))
		gtk_widget_set_visible(GTK_WIDGET(self), FALSE);
}

static void launch_position(LauncherWindow *self, guint position)
{
	g_autoptr(AppItem) item = g_list_model_get_item(G_LIST_MODEL(self->selection), position);
	if (item != NULL)
		launch_item(self, item);
}

static void on_launch_finished(LauncherWindow *self, gboolean ok)
{
	if (ok)
		gtk_window_destroy(GTK_WINDOW(self));
	else
		gtk_window_present(GTK_WINDOW(self));
}

static void on_grid_activated(LauncherWindow *self, guint position)
{
	launch_position(self, position);
}

static void on_search_activated(LauncherWindow *self)
{
	/* GTK_INVALID_LIST_POSITION yields no item. */
	launch_position(self, gtk_single_selection_get_selected(self->selection));
}

static void select_first(LauncherWindow *self)
{
	if (g_list_model_get_n_items(G_LIST_MODEL(self->selection)) > 0)
		gtk_grid_view_scroll_to(GTK_GRID_VIEW(self->grid), 0, GTK_LIST_SCROLL_SELECT, NULL);
}

static void on_search_changed(LauncherWindow *self)
{
	/* Typing in the grid is forwarded to the entry without moving the focus.
	 * Move it, or the grid would keep handling space and the arrow keys. */
	if ((gtk_widget_get_state_flags(self->search) & GTK_STATE_FLAG_FOCUS_WITHIN) == 0) {
		gtk_widget_grab_focus(self->search);
		gtk_editable_set_position(GTK_EDITABLE(self->search), -1);
	}
	app_list_set_query(self->apps, gtk_editable_get_text(GTK_EDITABLE(self->search)));
	select_first(self);
}

static gboolean on_search_key(LauncherWindow *self, guint key, guint code, GdkModifierType modifiers)
{
	(void)code;
	(void)modifiers;

	if (key != GDK_KEY_Down && key != GDK_KEY_KP_Down)
		return GDK_EVENT_PROPAGATE;
	guint position = gtk_single_selection_get_selected(self->selection);
	if (position != GTK_INVALID_LIST_POSITION) {
		/* This picks the item to focus, but the keyboard focus stays here. */
		gtk_grid_view_scroll_to(GTK_GRID_VIEW(self->grid), position,
		                        GTK_LIST_SCROLL_FOCUS | GTK_LIST_SCROLL_SELECT, NULL);
		gtk_widget_grab_focus(self->grid);
	}
	return GDK_EVENT_STOP;
}

static gboolean on_window_key(LauncherWindow *self, guint key, guint code, GdkModifierType modifiers)
{
	(void)code;
	(void)modifiers;

	if (key != GDK_KEY_Escape)
		return GDK_EVENT_PROPAGATE;
	gtk_window_close(GTK_WINDOW(self));
	return GDK_EVENT_STOP;
}

static void on_tile_clicked(GtkGestureClick *gesture, gint n_press, gdouble x, gdouble y,
                            gpointer user_data)
{
	GtkListItem *cell = user_data;
	GtkWidget *tile = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));
	GtkRoot *root = gtk_widget_get_root(tile);
	AppItem *item = gtk_list_item_get_item(cell);

	if (n_press == 1 && item != NULL && LAUNCHER_IS_WINDOW(root) && gtk_widget_contains(tile, x, y))
		launch_item(LAUNCHER_WINDOW(root), item);
}

/*
 * The grid's own single-click mode also selects whatever is below the pointer.
 * A resting pointer could then change what Enter launches, so clicks are
 * handled per tile instead.
 */
static void setup_cell(GtkSignalListItemFactory *factory, GtkListItem *cell)
{
	(void)factory;
	GtkWidget *tile = app_tile_new();
	GtkGesture *click = gtk_gesture_click_new();

	g_signal_connect(click, "released", G_CALLBACK(on_tile_clicked), cell);
	gtk_widget_add_controller(tile, GTK_EVENT_CONTROLLER(click));
	gtk_list_item_set_child(cell, tile);
}

static void bind_cell(GtkSignalListItemFactory *factory, GtkListItem *cell)
{
	AppItem *item = gtk_list_item_get_item(cell);
	const char *description = app_item_get_description(item);
	g_autofree char *label = g_strdup_printf("%s, %s, %s", app_item_get_name(item),
	                                         app_item_is_user(item) ? "user" : "global",
	                                         app_item_is_flatpak(item) ? "flatpak" : "native");
	(void)factory;

	app_tile_set_item(APP_TILE(gtk_list_item_get_child(cell)), item);
	gtk_list_item_set_accessible_label(cell, label);
	gtk_list_item_set_accessible_description(cell, description != NULL ? description : "");
}

static void show_state(LauncherWindow *self)
{
	const char *text = "";

	switch (app_list_get_state(self->apps)) {
	case APP_LIST_LOADING:
		text = "Looking for applications…";
		break;
	case APP_LIST_NO_APPS:
		text = "No applications found";
		break;
	case APP_LIST_NO_MATCH:
		text = "No matching applications";
		break;
	case APP_LIST_READY:
		gtk_stack_set_visible_child_name(GTK_STACK(self->stack), page_grid);
		return;
	}
	gtk_label_set_text(GTK_LABEL(self->status_label), text);
	gtk_stack_set_visible_child_name(GTK_STACK(self->stack), page_status);
}

static void show_error(LauncherWindow *self)
{
	const char *error = app_list_get_error(self->apps);

	gtk_label_set_text(GTK_LABEL(self->error_label), error != NULL ? error : "");
	gtk_widget_set_visible(self->error_label, error != NULL);
}

/* The compositor picks the output only once the window is mapped, so make it
 * fit all of them. */
static void set_size(LauncherWindow *self)
{
	GListModel *monitors = gdk_display_get_monitors(gtk_widget_get_display(GTK_WIDGET(self)));
	int32_t width = DEFAULT_WIDTH;
	int32_t height = DEFAULT_HEIGHT;

	for (guint i = 0; i < g_list_model_get_n_items(monitors); i++) {
		g_autoptr(GdkMonitor) monitor = g_list_model_get_item(monitors, i);
		GdkRectangle area;
		gdk_monitor_get_geometry(monitor, &area);
		if (area.width > SCREEN_MARGIN && area.height > SCREEN_MARGIN) {
			width = MIN(width, area.width - SCREEN_MARGIN);
			height = MIN(height, area.height - SCREEN_MARGIN);
		}
	}
	gtk_window_set_default_size(GTK_WINDOW(self), width, height);
}

static void set_up_layer(GtkWindow *window)
{
	if (!gtk_layer_is_supported()) {
		g_warning("The compositor does not support layer-shell, using a normal window");
		return;
	}
	gtk_layer_init_for_window(window);
	gtk_layer_set_namespace(window, "glnch");
	gtk_layer_set_layer(window, GTK_LAYER_SHELL_LAYER_OVERLAY);
#ifdef GLNCH_DEBUG
	/* Stopped at a breakpoint, an exclusive window would lock the keyboard. */
	gtk_layer_set_keyboard_mode(window, GTK_LAYER_SHELL_KEYBOARD_MODE_ON_DEMAND);
#else
	gtk_layer_set_keyboard_mode(window, GTK_LAYER_SHELL_KEYBOARD_MODE_EXCLUSIVE);
#endif
}

static void launcher_window_init(LauncherWindow *self)
{
	gtk_window_set_title(GTK_WINDOW(self), "glnch");
	gtk_window_set_decorated(GTK_WINDOW(self), FALSE);
	gtk_widget_add_css_class(GTK_WIDGET(self), "launcher");
	set_size(self);
	set_up_layer(GTK_WINDOW(self));
}

static GtkWidget *create_grid(LauncherWindow *self)
{
	GtkListItemFactory *factory = gtk_signal_list_item_factory_new();
	g_signal_connect(factory, "setup", G_CALLBACK(setup_cell), NULL);
	g_signal_connect(factory, "bind", G_CALLBACK(bind_cell), NULL);

	self->selection = gtk_single_selection_new(g_object_ref(app_list_get_items(self->apps)));
	self->grid = gtk_grid_view_new(GTK_SELECTION_MODEL(g_object_ref(self->selection)), factory);
	gtk_grid_view_set_min_columns(GTK_GRID_VIEW(self->grid), 2);
	gtk_grid_view_set_max_columns(GTK_GRID_VIEW(self->grid), 12);
	gtk_grid_view_set_tab_behavior(GTK_GRID_VIEW(self->grid), GTK_LIST_TAB_ITEM);
	g_signal_connect_object(self->grid, "activate", G_CALLBACK(on_grid_activated), self,
	                        G_CONNECT_SWAPPED);

	GtkWidget *scroller = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), self->grid);
	return scroller;
}

static GtkWidget *create_search(LauncherWindow *self)
{
	self->search = gtk_search_entry_new();
	gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(self->search), "Type to search");
	gtk_search_entry_set_search_delay(GTK_SEARCH_ENTRY(self->search), 0);
	gtk_search_entry_set_key_capture_widget(GTK_SEARCH_ENTRY(self->search), GTK_WIDGET(self));
	g_signal_connect_object(self->search, "search-changed", G_CALLBACK(on_search_changed), self,
	                        G_CONNECT_SWAPPED);
	g_signal_connect_object(self->search, "activate", G_CALLBACK(on_search_activated), self,
	                        G_CONNECT_SWAPPED);

	GtkEventController *keys = gtk_event_controller_key_new();
	gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
	g_signal_connect_object(keys, "key-pressed", G_CALLBACK(on_search_key), self, G_CONNECT_SWAPPED);
	gtk_widget_add_controller(self->search, keys);
	return self->search;
}

static void build_content(LauncherWindow *self)
{
	self->error_label = gtk_label_new(NULL);
	gtk_widget_add_css_class(self->error_label, "error-bar");
	gtk_label_set_wrap(GTK_LABEL(self->error_label), TRUE);
	gtk_label_set_xalign(GTK_LABEL(self->error_label), 0);

	self->status_label = gtk_label_new(NULL);
	gtk_widget_add_css_class(self->status_label, "status");

	self->stack = gtk_stack_new();
	gtk_widget_set_hexpand(self->stack, TRUE);
	gtk_widget_set_vexpand(self->stack, TRUE);
	gtk_stack_add_named(GTK_STACK(self->stack), create_grid(self), page_grid);
	gtk_stack_add_named(GTK_STACK(self->stack), self->status_label, page_status);

	GtkWidget *body = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	gtk_box_append(GTK_BOX(body), category_bar_new(self->apps));
	gtk_box_append(GTK_BOX(body), self->stack);

	GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_add_css_class(content, "content");
	gtk_box_append(GTK_BOX(content), create_search(self));
	gtk_box_append(GTK_BOX(content), self->error_label);
	gtk_box_append(GTK_BOX(content), body);
	gtk_window_set_child(GTK_WINDOW(self), content);
}

GtkWidget *launcher_window_new(GtkApplication *application, AppList *apps)
{
	g_return_val_if_fail(GTK_IS_APPLICATION(application) && APP_IS_LIST(apps), NULL);

	LauncherWindow *self = g_object_new(LAUNCHER_TYPE_WINDOW, "application", application, NULL);
	self->apps = g_object_ref(apps);
	build_content(self);

	/* Capture phase: Escape closes the window, whatever has the focus. */
	GtkEventController *keys = gtk_event_controller_key_new();
	gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
	g_signal_connect_object(keys, "key-pressed", G_CALLBACK(on_window_key), self, G_CONNECT_SWAPPED);
	gtk_widget_add_controller(GTK_WIDGET(self), keys);

	g_signal_connect_object(apps, "notify::state", G_CALLBACK(show_state), self, G_CONNECT_SWAPPED);
	g_signal_connect_object(apps, "notify::error", G_CALLBACK(show_error), self, G_CONNECT_SWAPPED);
	g_signal_connect_object(apps, "launch-finished", G_CALLBACK(on_launch_finished), self,
	                        G_CONNECT_SWAPPED);
	show_state(self);
	show_error(self);
	gtk_widget_grab_focus(self->search);
	return GTK_WIDGET(self);
}
