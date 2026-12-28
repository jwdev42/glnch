/*
 * glnch - GTK based application launcher
 * SPDX-FileCopyrightText: Copyright (c) 2026 Joerg Walter
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "view/window.h"

#include "view/app_tile.h"
#include "view/menu_bar.h"

#include <glib/gi18n.h>
#include <gtk4-layer-shell.h>

enum { SCREEN_MARGIN = 48 };

static const char page_grid[] = "grid";
static const char page_status[] = "status";

struct _LauncherWindow {
	GtkApplicationWindow parent_instance;

	AppList *apps;
	GtkSingleSelection *selection;

	uint32_t grid_columns;
	uint32_t grid_rows; /* visible without scrolling */

	/* Owned by the widget tree. */
	GtkWidget *search;
	GtkWidget *error_label;
	GtkWidget *stack;
	GtkWidget *scroller;
	GtkWidget *status_label;
	GtkWidget *grid;

	bool loading; /* the last state shown was APP_LIST_LOADING */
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

static void select_none(LauncherWindow *self)
{
	gtk_single_selection_set_selected(self->selection, GTK_INVALID_LIST_POSITION);
	if (g_list_model_get_n_items(G_LIST_MODEL(self->selection)) > 0)
		gtk_grid_view_scroll_to(GTK_GRID_VIEW(self->grid), 0, GTK_LIST_SCROLL_NONE, NULL);
}

/* While searching, the best match is selected, so that Enter launches it. Without
 * a query no application is better than another, so none is selected. */
static void select_best_match(LauncherWindow *self)
{
	if (*gtk_editable_get_text(GTK_EDITABLE(self->search)) == '\0') {
		select_none(self);
		return;
	}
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
	select_best_match(self);
}

static gboolean on_search_key(LauncherWindow *self, guint key, guint code, GdkModifierType modifiers)
{
	(void)code;
	(void)modifiers;

	if (key != GDK_KEY_Down && key != GDK_KEY_KP_Down)
		return GDK_EVENT_PROPAGATE;
	guint position = gtk_single_selection_get_selected(self->selection);
	if (position == GTK_INVALID_LIST_POSITION)
		position = 0;
	if (position < g_list_model_get_n_items(G_LIST_MODEL(self->selection))) {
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

static void setup_cell(GtkSignalListItemFactory *factory, GtkListItem *cell)
{
	(void)factory;
	gtk_list_item_set_child(cell, app_tile_new());
}

/* What a screen reader says. Complete phrases, so that they can be translated. */
static char *describe_item(AppItem *item)
{
	const char *name = app_item_get_name(item);

	if (app_item_is_user(item))
		return app_item_is_flatpak(item)
			? g_strdup_printf(_("%s, installed for you through Flatpak"), name)
			: g_strdup_printf(_("%s, installed for you natively"), name);
	return app_item_is_flatpak(item)
		? g_strdup_printf(_("%s, installed for all users through Flatpak"), name)
		: g_strdup_printf(_("%s, installed for all users natively"), name);
}

static void bind_cell(GtkSignalListItemFactory *factory, GtkListItem *cell)
{
	AppItem *item = gtk_list_item_get_item(cell);
	const char *description = app_item_get_description(item);
	g_autofree char *label = describe_item(item);
	(void)factory;

	app_tile_set_item(APP_TILE(gtk_list_item_get_child(cell)), item);
	gtk_list_item_set_accessible_label(cell, label);
	gtk_list_item_set_accessible_description(cell, description != NULL ? description : "");
}

static void show_state(LauncherWindow *self)
{
	const char *text = "";
	bool was_loading = self->loading;

	self->loading = app_list_get_state(self->apps) == APP_LIST_LOADING;
	switch (app_list_get_state(self->apps)) {
	case APP_LIST_LOADING:
		text = _("Looking for applications…");
		break;
	case APP_LIST_NO_APPS:
		text = _("No applications found");
		break;
	case APP_LIST_NO_MATCH:
		text = _("No matching applications");
		break;
	case APP_LIST_READY:
		gtk_stack_set_visible_child_name(GTK_STACK(self->stack), page_grid);
		/* The user may have typed before there was anything to select. */
		if (was_loading)
			select_best_match(self);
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

static int32_t natural_size(GtkWidget *widget, GtkOrientation orientation)
{
	int natural = 0;

	gtk_widget_measure(widget, orientation, -1, NULL, &natural, NULL, NULL);
	return natural;
}

/* The size of the tiles depends on the font and the style sheet, and the grid is
 * still empty. So measure a sample tile, and then the content around a grid that
 * has room for the wanted number of tiles. */
static void measure_content(LauncherWindow *self, int32_t *width, int32_t *height)
{
	GtkWidget *content = gtk_window_get_child(GTK_WINDOW(self));
	GtkWidget *tile = app_tile_new();

	gtk_box_append(GTK_BOX(content), tile);
	int32_t tile_width = natural_size(tile, GTK_ORIENTATION_HORIZONTAL);
	int32_t tile_height = natural_size(tile, GTK_ORIENTATION_VERTICAL);
	gtk_box_remove(GTK_BOX(content), tile);

	gtk_widget_set_size_request(self->scroller, (int32_t)self->grid_columns * tile_width,
	                            (int32_t)self->grid_rows * tile_height);
	*width = natural_size(content, GTK_ORIENTATION_HORIZONTAL);
	*height = natural_size(content, GTK_ORIENTATION_VERTICAL);
	/* Do not keep the window from being smaller on a small screen. */
	gtk_widget_set_size_request(self->scroller, -1, -1);
}

/* The compositor picks the output only once the window is mapped, so make it
 * fit all of them. */
static void set_size(LauncherWindow *self)
{
	GListModel *monitors = gdk_display_get_monitors(gtk_widget_get_display(GTK_WIDGET(self)));
	int32_t width = 0;
	int32_t height = 0;

	measure_content(self, &width, &height);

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
	set_up_layer(GTK_WINDOW(self));
}

static GtkWidget *create_grid(LauncherWindow *self)
{
	GtkListItemFactory *factory = gtk_signal_list_item_factory_new();
	g_signal_connect(factory, "setup", G_CALLBACK(setup_cell), NULL);
	g_signal_connect(factory, "bind", G_CALLBACK(bind_cell), NULL);

	/* By default, one item would always be selected. */
	self->selection = g_object_new(GTK_TYPE_SINGLE_SELECTION, "autoselect", FALSE, "can-unselect", TRUE,
	                               "model", app_list_get_items(self->apps), NULL);
	self->grid = gtk_grid_view_new(GTK_SELECTION_MODEL(g_object_ref(self->selection)), factory);
	gtk_grid_view_set_min_columns(GTK_GRID_VIEW(self->grid), self->grid_columns);
	gtk_grid_view_set_max_columns(GTK_GRID_VIEW(self->grid), self->grid_columns);
	gtk_grid_view_set_tab_behavior(GTK_GRID_VIEW(self->grid), GTK_LIST_TAB_ITEM);
	g_signal_connect_object(self->grid, "activate", G_CALLBACK(on_grid_activated), self,
	                        G_CONNECT_SWAPPED);

	/* Scrolls horizontally only if the screen is too narrow for the font size. */
	self->scroller = gtk_scrolled_window_new();
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(self->scroller), self->grid);
	return self->scroller;
}

static GtkWidget *create_search(LauncherWindow *self)
{
	self->search = gtk_search_entry_new();
	gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(self->search), _("Type to search"));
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
	gtk_widget_set_visible(self->error_label, FALSE);

	self->status_label = gtk_label_new(NULL);
	gtk_widget_add_css_class(self->status_label, "status");

	self->stack = gtk_stack_new();
	gtk_widget_set_hexpand(self->stack, TRUE);
	gtk_widget_set_vexpand(self->stack, TRUE);
	gtk_stack_add_named(GTK_STACK(self->stack), create_grid(self), page_grid);
	gtk_stack_add_named(GTK_STACK(self->stack), self->status_label, page_status);

	GtkWidget *body = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_widget_add_css_class(body, "main-area");
	gtk_box_append(GTK_BOX(body), menu_bar_new(self->apps));
	gtk_box_append(GTK_BOX(body), self->stack);

	GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_add_css_class(content, "content");
	gtk_box_append(GTK_BOX(content), create_search(self));
	gtk_box_append(GTK_BOX(content), self->error_label);
	gtk_box_append(GTK_BOX(content), body);
	gtk_window_set_child(GTK_WINDOW(self), content);
}

GtkWidget *launcher_window_new(GtkApplication *application, AppList *apps, uint32_t grid_columns,
                               uint32_t grid_rows)
{
	g_return_val_if_fail(GTK_IS_APPLICATION(application) && APP_IS_LIST(apps), NULL);
	g_return_val_if_fail(grid_columns > 0 && grid_rows > 0, NULL);

	LauncherWindow *self = g_object_new(LAUNCHER_TYPE_WINDOW, "application", application, NULL);
	self->apps = g_object_ref(apps);
	self->grid_columns = grid_columns;
	self->grid_rows = grid_rows;
	build_content(self);
	set_size(self);

	/* Capture phase: Escape closes the window, whatever has the focus. */
	GtkEventController *keys = gtk_event_controller_key_new();
	gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
	g_signal_connect_object(keys, "key-pressed", G_CALLBACK(on_window_key), self, G_CONNECT_SWAPPED);
	gtk_widget_add_controller(GTK_WIDGET(self), keys);

	g_signal_connect_object(apps, "notify::state", G_CALLBACK(show_state), self, G_CONNECT_SWAPPED);
	g_signal_connect_object(apps, "notify::error", G_CALLBACK(show_error), self, G_CONNECT_SWAPPED);
	g_signal_connect_object(apps, "selection-changed", G_CALLBACK(select_none), self, G_CONNECT_SWAPPED);
	g_signal_connect_object(apps, "launch-finished", G_CALLBACK(on_launch_finished), self,
	                        G_CONNECT_SWAPPED);
	show_state(self);
	show_error(self);
	gtk_widget_grab_focus(self->search);
	return GTK_WIDGET(self);
}
