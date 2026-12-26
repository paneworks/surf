#include "surf_webkit_internal.h"

#include <string.h>

#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/gdkwayland.h>
#endif
#ifdef GDK_WINDOWING_X11
#include <gdk/gdkx.h>
#endif

/* Event ring buffer and lookup helpers */

void
rt_push_event(SurfRuntime *rt, const SurfEvent *ev, const char *s0, const char *s1)
{
    uint32_t idx;
    if (!rt || !ev)
        return;

    if (rt->ev_count >= SURF_EV_CAP) {
        g_free(rt->ring[rt->ev_head].str0);
        g_free(rt->ring[rt->ev_head].str1);
        rt->ring[rt->ev_head].str0 = NULL;
        rt->ring[rt->ev_head].str1 = NULL;
        rt->ev_head = (rt->ev_head + 1) % SURF_EV_CAP;
        rt->ev_count--;
    }

    idx = (rt->ev_head + rt->ev_count) % SURF_EV_CAP;
    rt->ring[idx].ev = *ev;
    rt->ring[idx].str0 = s0 ? g_strdup(s0) : NULL;
    rt->ring[idx].str1 = s1 ? g_strdup(s1) : NULL;
    rt->ev_count++;
}

ClientSlot *
rt_find_client(SurfRuntime *rt, uint64_t cid)
{
    guint i;
    if (!rt || cid == 0 || !rt->clients)
        return NULL;
    for (i = 0; i < rt->clients->len; ++i) {
        ClientSlot *s = (ClientSlot *)g_ptr_array_index(rt->clients, i);
        if (s && s->id == cid)
            return s;
    }
    return NULL;
}

uint64_t
rt_store_policy(SurfRuntime *rt, WebKitPolicyDecision *d)
{
    PendingPolicy entry;
    entry.id = rt->next_id++;
    entry.decision = g_object_ref(d);
    g_array_append_val(rt->policies, entry);
    return entry.id;
}

uint64_t
rt_store_perm(SurfRuntime *rt, WebKitPermissionRequest *r)
{
    PendingPerm entry;
    entry.id = rt->next_id++;
    entry.request = g_object_ref(r);
    g_array_append_val(rt->perms, entry);
    return entry.id;
}

/* Runtime lifecycle and unified GLib + POSIX poll */

SurfRuntime *
impl_surf_rt_new(const char *backend_hint)
{
    GdkDisplay *dpy;
    SurfRuntime *rt;
    uint32_t backend = SURF_BACKEND_OTHER;

    if (backend_hint && (strcmp(backend_hint, "wayland") == 0 || strcmp(backend_hint, "x11") == 0))
        g_setenv("GDK_BACKEND", backend_hint, TRUE);

    if (!gtk_init_check(NULL, NULL))
        return NULL;

    dpy = gdk_display_get_default();
    if (!dpy)
        return NULL;

#ifdef GDK_WINDOWING_WAYLAND
    if (GDK_IS_WAYLAND_DISPLAY(dpy))
        backend = SURF_BACKEND_WAYLAND;
#endif
#ifdef GDK_WINDOWING_X11
    if (backend == SURF_BACKEND_OTHER && GDK_IS_X11_DISPLAY(dpy))
        backend = SURF_BACKEND_X11;
#endif

    rt = g_new0(SurfRuntime, 1);
    rt->backend_kind = backend;
    rt->next_id = 1;
    rt->clients = g_ptr_array_new();
    rt->policies = g_array_new(FALSE, TRUE, sizeof(PendingPolicy));
    rt->perms = g_array_new(FALSE, TRUE, sizeof(PendingPerm));
    rt->key_binds = g_array_new(FALSE, TRUE, sizeof(KeyBindEntry));
    rt->btn_binds = g_array_new(FALSE, TRUE, sizeof(BtnBindEntry));
    return rt;
}

void
impl_surf_rt_free(SurfRuntime *rt)
{
    guint i;
    if (!rt)
        return;

    while (rt->clients->len > 0) {
        ClientSlot *s = (ClientSlot *)g_ptr_array_remove_index_fast(rt->clients, 0);
        free_client_slot(s);
    }
    g_ptr_array_free(rt->clients, TRUE);

    for (i = 0; i < rt->policies->len; ++i) {
        PendingPolicy *p = &g_array_index(rt->policies, PendingPolicy, i);
        if (p->decision) {
            webkit_policy_decision_ignore(p->decision);
            g_object_unref(p->decision);
        }
    }
    g_array_free(rt->policies, TRUE);

    for (i = 0; i < rt->perms->len; ++i) {
        PendingPerm *p = &g_array_index(rt->perms, PendingPerm, i);
        if (p->request) {
            webkit_permission_request_deny(p->request);
            g_object_unref(p->request);
        }
    }
    g_array_free(rt->perms, TRUE);

    for (i = 0; i < SURF_EV_CAP; ++i) {
        g_free(rt->ring[i].str0);
        g_free(rt->ring[i].str1);
    }
    g_free(rt->cur_str0);
    g_free(rt->cur_str1);
    g_array_free(rt->key_binds, TRUE);
    g_array_free(rt->btn_binds, TRUE);
    g_free(rt->g_fds);
    g_free(rt->p_fds);
    if (rt->css_provider) {
        GdkScreen *screen = gdk_screen_get_default();
        if (screen) {
            gtk_style_context_remove_provider_for_screen(
                screen, GTK_STYLE_PROVIDER(rt->css_provider));
        }
        g_clear_object(&rt->css_provider);
    }
    g_free(rt);
}

uint32_t
impl_surf_rt_backend_kind(SurfRuntime *rt)
{
    return rt ? rt->backend_kind : SURF_BACKEND_OTHER;
}

uint64_t
impl_surf_rt_poll_step(SurfRuntime *rt, const int32_t *extra_fds,
                       uint32_t n_extra_fds, int32_t timeout_ms)
{
    GMainContext *ctx;
    gboolean acquired;
    gint max_prio = 0;
    gboolean ready;
    gint glib_timeout = -1;
    gint n_glib;
    int eff_timeout;
    uint32_t n_ext;
    int total_fds;
    int prc;
    uint64_t mask = 0;
    int i;

    if (!rt)
        return 0;

    ctx = g_main_context_default();
    acquired = g_main_context_acquire(ctx);
    ready = g_main_context_prepare(ctx, &max_prio);

    if (rt->g_fds_cap < 16) {
        rt->g_fds_cap = 16;
        rt->g_fds = g_realloc(rt->g_fds, (size_t)rt->g_fds_cap * sizeof(GPollFD));
    }
    for (;;) {
        n_glib = g_main_context_query(ctx, max_prio, &glib_timeout, rt->g_fds, rt->g_fds_cap);
        if (n_glib <= rt->g_fds_cap)
            break;
        rt->g_fds_cap = n_glib + 16;
        rt->g_fds = g_realloc(rt->g_fds, (size_t)rt->g_fds_cap * sizeof(GPollFD));
    }

    if (ready) {
        eff_timeout = 0;
    } else if (glib_timeout < 0) {
        eff_timeout = timeout_ms;
    } else if (timeout_ms < 0) {
        eff_timeout = glib_timeout;
    } else {
        eff_timeout = (glib_timeout < timeout_ms) ? glib_timeout : timeout_ms;
    }

    n_ext = (extra_fds && n_extra_fds > 0) ? n_extra_fds : 0;
    if (n_ext > SURF_MAX_EXT_FDS)
        n_ext = SURF_MAX_EXT_FDS;
    total_fds = n_glib + (int)n_ext;

    if (total_fds > rt->p_fds_cap) {
        rt->p_fds_cap = total_fds + 16;
        rt->p_fds = g_realloc(rt->p_fds, (size_t)rt->p_fds_cap * sizeof(struct pollfd));
    }

    for (i = 0; i < n_glib; ++i) {
        rt->p_fds[i].fd = rt->g_fds[i].fd;
        rt->p_fds[i].events = (short)rt->g_fds[i].events;
        rt->p_fds[i].revents = 0;
    }
    for (i = 0; i < (int)n_ext; ++i) {
        rt->p_fds[n_glib + i].fd = extra_fds[i];
        rt->p_fds[n_glib + i].events = (extra_fds[i] >= 0) ? POLLIN : 0;
        rt->p_fds[n_glib + i].revents = 0;
    }

    prc = poll(rt->p_fds, (nfds_t)total_fds, eff_timeout);
    if (prc > 0) {
        for (i = 0; i < n_glib; ++i)
            rt->g_fds[i].revents = (gushort)rt->p_fds[i].revents;
        for (i = 0; i < (int)n_ext; ++i) {
            short rev = rt->p_fds[n_glib + i].revents;
            if (extra_fds[i] >= 0 && (rev & (POLLIN | POLLERR | POLLHUP)))
                mask |= ((uint64_t)1u << (uint32_t)i);
        }
    } else {
        for (i = 0; i < n_glib; ++i)
            rt->g_fds[i].revents = 0;
    }

    if (g_main_context_check(ctx, max_prio, rt->g_fds, n_glib) || ready)
        g_main_context_dispatch(ctx);

    if (acquired)
        g_main_context_release(ctx);

    return mask;
}

uint32_t
impl_surf_rt_next_event(SurfRuntime *rt, SurfEvent *out_ev)
{
    EventSlot *slot;
    if (!rt || !out_ev || rt->ev_count == 0)
        return 0;

    slot = &rt->ring[rt->ev_head];
    *out_ev = slot->ev;

    g_free(rt->cur_str0);
    g_free(rt->cur_str1);
    rt->cur_str0 = slot->str0;
    rt->cur_str1 = slot->str1;
    slot->str0 = NULL;
    slot->str1 = NULL;

    rt->ev_head = (rt->ev_head + 1) % SURF_EV_CAP;
    rt->ev_count--;
    return 1;
}

const char *
impl_surf_rt_event_str0(SurfRuntime *rt)
{
    return (rt && rt->cur_str0) ? rt->cur_str0 : "";
}

const char *
impl_surf_rt_event_str1(SurfRuntime *rt)
{
    return (rt && rt->cur_str1) ? rt->cur_str1 : "";
}

/* Declarative key and mouse button match tables */

void
impl_surf_rt_set_kiosk(SurfRuntime *rt, uint32_t enabled)
{
    if (rt)
        rt->kiosk_mode = enabled ? 1u : 0u;
}

void
impl_surf_rt_clear_binds(SurfRuntime *rt)
{
    if (!rt)
        return;
    g_array_set_size(rt->key_binds, 0);
    g_array_set_size(rt->btn_binds, 0);
}

void
impl_surf_rt_add_key_bind(SurfRuntime *rt, uint32_t bind_id, uint32_t mod_mask,
                          uint32_t keyval)
{
    KeyBindEntry kb;
    if (!rt)
        return;
    kb.bind_id = bind_id;
    kb.mod_mask = mod_mask;
    kb.keyval = gdk_keyval_to_lower(keyval);
    g_array_append_val(rt->key_binds, kb);
}

void
impl_surf_rt_add_btn_bind(SurfRuntime *rt, uint32_t bind_id, uint32_t target_mask,
                          uint32_t mod_mask, uint32_t button, uint32_t stop_event)
{
    BtnBindEntry bb;
    if (!rt)
        return;
    bb.bind_id = bind_id;
    bb.target_mask = target_mask;
    bb.mod_mask = mod_mask;
    bb.button = button;
    bb.stop_event = stop_event ? 1u : 0u;
    g_array_append_val(rt->btn_binds, bb);
}

/* Exported vtable */

static const SurfBridgeVtable k_surf_vtable = {
    .surf_rt_new                   = impl_surf_rt_new,
    .surf_rt_free                  = impl_surf_rt_free,
    .surf_rt_backend_kind          = impl_surf_rt_backend_kind,
    .surf_rt_poll_step             = impl_surf_rt_poll_step,
    .surf_rt_next_event            = impl_surf_rt_next_event,
    .surf_rt_event_str0            = impl_surf_rt_event_str0,
    .surf_rt_event_str1            = impl_surf_rt_event_str1,
    .surf_rt_set_kiosk             = impl_surf_rt_set_kiosk,
    .surf_rt_clear_binds           = impl_surf_rt_clear_binds,
    .surf_rt_add_key_bind          = impl_surf_rt_add_key_bind,
    .surf_rt_add_btn_bind          = impl_surf_rt_add_btn_bind,
    .surf_client_create            = impl_surf_client_create,
    .surf_client_show_window       = impl_surf_client_show_window,
    .surf_client_destroy_window    = impl_surf_client_destroy_window,
    .surf_client_stop_and_drop     = impl_surf_client_stop_and_drop,
    .surf_client_page_id           = impl_surf_client_page_id,
    .surf_client_set_title         = impl_surf_client_set_title,
    .surf_client_set_fullscreen    = impl_surf_client_set_fullscreen,
    .surf_client_sync_display      = impl_surf_client_sync_display,
    .surf_view_load_uri            = impl_surf_view_load_uri,
    .surf_view_load_alternate_html = impl_surf_view_load_alternate_html,
    .surf_view_get_uri             = impl_surf_view_get_uri,
    .surf_view_reload              = impl_surf_view_reload,
    .surf_view_stop_loading        = impl_surf_view_stop_loading,
    .surf_view_go_back             = impl_surf_view_go_back,
    .surf_view_go_forward          = impl_surf_view_go_forward,
    .surf_view_set_zoom            = impl_surf_view_set_zoom,
    .surf_view_get_zoom            = impl_surf_view_get_zoom,
    .surf_view_eval_js             = impl_surf_view_eval_js,
    .surf_view_clear_styles        = impl_surf_view_clear_styles,
    .surf_view_add_style           = impl_surf_view_add_style,
    .surf_view_find_search         = impl_surf_view_find_search,
    .surf_view_find_next           = impl_surf_view_find_next,
    .surf_view_find_prev           = impl_surf_view_find_prev,
    .surf_view_find_finish         = impl_surf_view_find_finish,
    .surf_view_find_text           = impl_surf_view_find_text,
    .surf_view_print               = impl_surf_view_print,
    .surf_view_toggle_inspector    = impl_surf_view_toggle_inspector,
    .surf_set_bool_setting         = impl_surf_set_bool_setting,
    .surf_set_int_setting          = impl_surf_set_int_setting,
    .surf_set_str_setting          = impl_surf_set_str_setting,
    .surf_set_str_list_setting     = impl_surf_set_str_list_setting,
    .surf_set_user_agent           = impl_surf_set_user_agent,
    .surf_set_dark_mode            = impl_surf_set_dark_mode,
    .surf_set_cookie_policy        = impl_surf_set_cookie_policy,
    .surf_set_tls_strict           = impl_surf_set_tls_strict,
    .surf_set_cache_model          = impl_surf_set_cache_model,
    .surf_allow_tls_cert_file      = impl_surf_allow_tls_cert_file,
    .surf_get_tls_info             = impl_surf_get_tls_info,
    .surf_clear_failed_cert        = impl_surf_clear_failed_cert,
    .surf_show_cert_dialog         = impl_surf_show_cert_dialog,
    .surf_clipboard_set            = impl_surf_clipboard_set,
    .surf_clipboard_request        = impl_surf_clipboard_request,
    .surf_policy_respond           = impl_surf_policy_respond,
    .surf_permission_respond       = impl_surf_permission_respond,
    .surf_ui_apply_css             = impl_surf_ui_apply_css,
    .surf_ui_set_progress          = impl_surf_ui_set_progress,
    .surf_ui_set_status            = impl_surf_ui_set_status,
    .surf_ui_omnibar_open          = impl_surf_ui_omnibar_open,
    .surf_ui_omnibar_close         = impl_surf_ui_omnibar_close,
    .surf_ui_omnibar_clear_items   = impl_surf_ui_omnibar_clear_items,
    .surf_ui_omnibar_add_item      = impl_surf_ui_omnibar_add_item,
    .surf_ui_omnibar_is_open       = impl_surf_ui_omnibar_is_open,
};

const SurfBridgeVtable *
surf_impl_vtable(void)
{
    return &k_surf_vtable;
}
