#include "surf_webkit_internal.h"

/* Window overlay construction */

void
build_client_overlay(ClientSlot *slot, GtkWidget *win)
{
    GtkWidget *overlay;
    GtkWidget *progress_bar;
    GtkWidget *status_pill;
    GtkWidget *omni_backdrop;
    GtkWidget *omni_box;
    GtkWidget *omni_header;
    GtkWidget *omni_badge;
    GtkWidget *omni_hint;
    GtkWidget *omni_entry;
    GtkWidget *omni_scroll;
    GtkWidget *omni_list;

    overlay = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(win), overlay);
    gtk_container_add(GTK_CONTAINER(overlay), GTK_WIDGET(slot->view));

    progress_bar = gtk_progress_bar_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(progress_bar), "surf-progress");
    gtk_widget_set_valign(progress_bar, GTK_ALIGN_START);
    gtk_widget_set_halign(progress_bar, GTK_ALIGN_FILL);
    gtk_widget_set_hexpand(progress_bar, TRUE);
    gtk_widget_set_size_request(progress_bar, -1, 2);
    gtk_widget_set_no_show_all(progress_bar, TRUE);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), progress_bar);
    gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(overlay), progress_bar, TRUE);

    status_pill = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(status_pill), "surf-status-pill");
    gtk_widget_set_halign(status_pill, GTK_ALIGN_START);
    gtk_widget_set_valign(status_pill, GTK_ALIGN_END);
    gtk_label_set_ellipsize(GTK_LABEL(status_pill), PANGO_ELLIPSIZE_MIDDLE);
    gtk_label_set_max_width_chars(GTK_LABEL(status_pill), 80);
    gtk_label_set_single_line_mode(GTK_LABEL(status_pill), TRUE);
    gtk_widget_set_no_show_all(status_pill, TRUE);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), status_pill);
    gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(overlay), status_pill, TRUE);

    omni_backdrop = gtk_event_box_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(omni_backdrop), "surf-backdrop");
    gtk_widget_set_halign(omni_backdrop, GTK_ALIGN_FILL);
    gtk_widget_set_valign(omni_backdrop, GTK_ALIGN_FILL);
    gtk_widget_add_events(omni_backdrop, GDK_BUTTON_PRESS_MASK);
    gtk_widget_set_no_show_all(omni_backdrop, TRUE);
    g_signal_connect(G_OBJECT(omni_backdrop), "button-press-event",
                     G_CALLBACK(on_omni_backdrop_press), slot);

    omni_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(omni_box), "surf-omnibar");
    gtk_widget_set_valign(omni_box, GTK_ALIGN_START);
    gtk_widget_set_halign(omni_box, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(omni_box, 56);
    gtk_widget_set_size_request(omni_box, 720, -1);
    gtk_container_add(GTK_CONTAINER(omni_backdrop), omni_box);

    omni_header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_style_context_add_class(gtk_widget_get_style_context(omni_header), "surf-omnibar-header");

    omni_badge = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(omni_badge), "surf-omnibar-badge");
    gtk_box_pack_start(GTK_BOX(omni_header), omni_badge, FALSE, FALSE, 0);

    omni_hint = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(omni_hint), "surf-omnibar-hint");
    gtk_widget_set_hexpand(omni_hint, TRUE);
    gtk_label_set_xalign(GTK_LABEL(omni_hint), 1.0f);
    gtk_box_pack_end(GTK_BOX(omni_header), omni_hint, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(omni_box), omni_header, FALSE, FALSE, 0);

    omni_entry = gtk_entry_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(omni_entry), "surf-omnibar-entry");
    gtk_entry_set_has_frame(GTK_ENTRY(omni_entry), FALSE);
    gtk_entry_set_placeholder_text(
        GTK_ENTRY(omni_entry),
        "Enter URL, ?bang query, or search history & bookmarks...");
    g_signal_connect(G_OBJECT(omni_entry), "key-press-event",
                     G_CALLBACK(on_omni_entry_key), slot);
    g_signal_connect(G_OBJECT(omni_entry), "changed",
                     G_CALLBACK(on_omni_entry_changed), slot);
    gtk_box_pack_start(GTK_BOX(omni_box), omni_entry, FALSE, FALSE, 0);

    omni_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_style_context_add_class(gtk_widget_get_style_context(omni_scroll), "surf-omnibar-scroll");
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(omni_scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(omni_scroll), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(omni_scroll), 420);
    gtk_widget_set_no_show_all(omni_scroll, TRUE);

    omni_list = gtk_list_box_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(omni_list), "surf-omnibar-list");
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(omni_list), GTK_SELECTION_SINGLE);
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(omni_list), TRUE);
    g_signal_connect(G_OBJECT(omni_list), "row-activated",
                     G_CALLBACK(on_omni_row_activated), slot);
    gtk_container_add(GTK_CONTAINER(omni_scroll), omni_list);
    gtk_widget_show(omni_list);
    gtk_box_pack_start(GTK_BOX(omni_box), omni_scroll, FALSE, FALSE, 0);

    gtk_widget_show_all(omni_box);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), omni_backdrop);

    slot->overlay = overlay;
    slot->progress_bar = progress_bar;
    slot->status_pill = status_pill;
    slot->omni_backdrop = omni_backdrop;
    slot->omni_box = omni_box;
    slot->omni_badge = omni_badge;
    slot->omni_hint = omni_hint;
    slot->omni_entry = omni_entry;
    slot->omni_scroll = omni_scroll;
    slot->omni_list = omni_list;
    slot->omni_open = 0u;
    slot->omni_mode = 0u;
    slot->omni_suppress_change = 0u;
}

/* Styling, progress bar, and status pill */

void
impl_surf_ui_apply_css(SurfRuntime *rt, const char *css)
{
    GdkScreen *screen;
    if (!rt)
        return;
    screen = gdk_screen_get_default();
    if (!screen)
        return;

    if (rt->css_provider) {
        gtk_style_context_remove_provider_for_screen(
            screen, GTK_STYLE_PROVIDER(rt->css_provider));
        g_clear_object(&rt->css_provider);
    }
    if (css && css[0]) {
        rt->css_provider = gtk_css_provider_new();
        gtk_css_provider_load_from_data(rt->css_provider, css, -1, NULL);
        gtk_style_context_add_provider_for_screen(
            screen, GTK_STYLE_PROVIDER(rt->css_provider),
            GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }
}

void
impl_surf_ui_set_progress(SurfRuntime *rt, uint64_t cid, int32_t pct)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (!slot || !slot->progress_bar)
        return;
    if (pct > 0 && pct < 100) {
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(slot->progress_bar),
                                      (double)pct / 100.0);
        gtk_widget_show(slot->progress_bar);
    } else {
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(slot->progress_bar), 0.0);
        gtk_widget_hide(slot->progress_bar);
    }
}

void
impl_surf_ui_set_status(SurfRuntime *rt, uint64_t cid, const char *text, uint32_t visible)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (!slot || !slot->status_pill)
        return;
    gtk_label_set_text(GTK_LABEL(slot->status_pill), text ? text : "");
    if (visible && text && text[0])
        gtk_widget_show(slot->status_pill);
    else
        gtk_widget_hide(slot->status_pill);
}
