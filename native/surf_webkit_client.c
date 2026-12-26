#include "surf_webkit_internal.h"

/* Client slot teardown and lifecycle */

void
free_client_slot(ClientSlot *slot)
{
    if (!slot)
        return;
    if (slot->context)
        g_signal_handlers_disconnect_by_data(slot->context, slot);
    if (slot->omni_entry)
        g_signal_handlers_disconnect_by_data(slot->omni_entry, slot);
    if (slot->omni_list)
        g_signal_handlers_disconnect_by_data(slot->omni_list, slot);
    if (slot->omni_backdrop)
        g_signal_handlers_disconnect_by_data(slot->omni_backdrop, slot);
    if (slot->win) {
        g_signal_handlers_disconnect_by_data(slot->win, slot);
        gtk_widget_destroy(slot->win);
        slot->win = NULL;
    }
    slot->overlay = NULL;
    slot->progress_bar = NULL;
    slot->status_pill = NULL;
    slot->omni_backdrop = NULL;
    slot->omni_box = NULL;
    slot->omni_badge = NULL;
    slot->omni_hint = NULL;
    slot->omni_entry = NULL;
    slot->omni_scroll = NULL;
    slot->omni_list = NULL;
    slot->omni_open = 0u;
    if (slot->view) {
        g_signal_handlers_disconnect_by_data(slot->view, slot);
        webkit_web_view_stop_loading(slot->view);
        g_object_unref(slot->view);
        slot->view = NULL;
    }
    g_clear_object(&slot->mousepos);
    g_clear_object(&slot->cert);
    g_clear_object(&slot->failedcert);
    g_free(slot);
}

uint64_t
impl_surf_client_create(SurfRuntime *rt, uint32_t ephemeral,
                        const char *cache_dir, const char *cookie_file)
{
    WebKitSettings *settings;
    WebKitUserContentManager *ucm;
    WebKitWebContext *context;
    WebKitWebView *view;
    ClientSlot *slot;

    if (!rt)
        return 0;

    settings = webkit_settings_new();
    ucm = webkit_user_content_manager_new();

    if (ephemeral) {
        context = webkit_web_context_new_ephemeral();
    } else {
        const char *cdir = (cache_dir && cache_dir[0]) ? cache_dir : NULL;
        WebKitWebsiteDataManager *dm = webkit_website_data_manager_new(
            "base-cache-directory", cdir,
            "base-data-directory", cdir,
            NULL);
        context = webkit_web_context_new_with_website_data_manager(dm);
        g_object_unref(dm);
        if (cookie_file && cookie_file[0]) {
            webkit_cookie_manager_set_persistent_storage(
                webkit_web_context_get_cookie_manager(context),
                cookie_file, WEBKIT_COOKIE_PERSISTENT_STORAGE_TEXT);
        }
    }

    view = WEBKIT_WEB_VIEW(g_object_new(
        WEBKIT_TYPE_WEB_VIEW,
        "settings", settings,
        "user-content-manager", ucm,
        "web-context", context,
        NULL));
    g_object_ref_sink(view);
    g_object_unref(settings);
    g_object_unref(ucm);
    g_object_unref(context);

    slot = g_new0(ClientSlot, 1);
    slot->id = rt->next_id++;
    slot->rt = rt;
    slot->view = view;
    slot->context = webkit_web_view_get_context(view);
    g_ptr_array_add(rt->clients, slot);

    g_signal_connect(G_OBJECT(slot->context), "download-started",
                     G_CALLBACK(on_download_started), slot);
    connect_view_signals(slot);
    return slot->id;
}

void
impl_surf_client_show_window(SurfRuntime *rt, uint64_t cid,
                             const char *wm_class, const char *role,
                             int32_t width, int32_t height, uint32_t hide_bg)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    GtkWidget *win;
    GdkWindow *gwin;

    if (!slot || !slot->view || slot->win)
        return;

    win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    if (wm_class && wm_class[0])
        gtk_window_set_wmclass(GTK_WINDOW(win), wm_class, "Surf");
    if (role && role[0])
        gtk_window_set_role(GTK_WINDOW(win), role);
    if (width > 0 && height > 0)
        gtk_window_set_default_size(GTK_WINDOW(win), width, height);

    g_signal_connect(G_OBJECT(win), "destroy",            G_CALLBACK(on_destroy_win), slot);
    g_signal_connect(G_OBJECT(win), "enter-notify-event", G_CALLBACK(on_win_event), slot);
    g_signal_connect(G_OBJECT(win), "key-press-event",    G_CALLBACK(on_win_event), slot);
    g_signal_connect(G_OBJECT(win), "leave-notify-event", G_CALLBACK(on_win_event), slot);
    g_signal_connect(G_OBJECT(win), "window-state-event", G_CALLBACK(on_win_event), slot);

    build_client_overlay(slot, win);
    slot->win = win;

    gtk_widget_show_all(win);
    gtk_widget_grab_focus(GTK_WIDGET(slot->view));

    if (hide_bg) {
        GdkRGBA bg = { 0.0, 0.0, 0.0, 0.0 };
        webkit_web_view_set_background_color(slot->view, &bg);
    }
    if (!rt->kiosk_mode) {
        gwin = gtk_widget_get_window(win);
        if (gwin)
            gdk_window_set_events(gwin, GDK_ALL_EVENTS_MASK);
    }
}

void
impl_surf_client_destroy_window(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->win)
        gtk_widget_destroy(slot->win);
}

void
impl_surf_client_stop_and_drop(SurfRuntime *rt, uint64_t cid)
{
    guint i;
    if (!rt || cid == 0)
        return;
    for (i = 0; i < rt->clients->len; ++i) {
        ClientSlot *s = (ClientSlot *)g_ptr_array_index(rt->clients, i);
        if (s && s->id == cid) {
            g_ptr_array_remove_index_fast(rt->clients, i);
            free_client_slot(s);
            return;
        }
    }
}

uint64_t
impl_surf_client_page_id(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    return (slot && slot->view) ? webkit_web_view_get_page_id(slot->view) : 0;
}

void
impl_surf_client_set_title(SurfRuntime *rt, uint64_t cid, const char *title)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->win)
        gtk_window_set_title(GTK_WINDOW(slot->win), title ? title : "");
}

void
impl_surf_client_set_fullscreen(SurfRuntime *rt, uint64_t cid, uint32_t enabled)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (!slot || !slot->win)
        return;
    if (enabled)
        gtk_window_fullscreen(GTK_WINDOW(slot->win));
    else
        gtk_window_unfullscreen(GTK_WINDOW(slot->win));
}

void
impl_surf_client_sync_display(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->win) {
        GdkDisplay *dpy = gtk_widget_get_display(slot->win);
        if (dpy)
            gdk_display_sync(dpy);
    }
}
