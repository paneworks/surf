#define _GNU_SOURCE

#include "wpe_internal.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_wpe_anchor = 0;

static void
setup_wpe_bundle_env(void)
{
    Dl_info info;
    const char *slash;
    char dir[512];
    char cand[640];
    if (!dladdr(&g_wpe_anchor, &info) || !info.dli_fname || !info.dli_fname[0])
        return;
    slash = strrchr(info.dli_fname, '/');
    if (!slash)
        return;
    snprintf(dir, sizeof(dir), "%.*s", (int)(slash - info.dli_fname), info.dli_fname);
    snprintf(cand, sizeof(cand), "%s/libexec/wpe-webkit-2.0", dir);
    if (access(cand, R_OK | X_OK) == 0)
        setenv("WEBKIT_EXEC_PATH", cand, 0);
    snprintf(cand, sizeof(cand), "%s/lib/gio/modules", dir);
    if (access(cand, R_OK | X_OK) == 0)
        setenv("GIO_EXTRA_MODULES", cand, 0);
    snprintf(cand, sizeof(cand), "%s/lib/gstreamer-1.0", dir);
    if (access(cand, R_OK | X_OK) == 0)
        setenv("GST_PLUGIN_SYSTEM_PATH_1_0", cand, 0);
}

/* Event ring buffer and lookup helpers */

void
rt_push_event(EngineRuntime *rt, const EngineEvent *ev, const char *s0, const char *s1)
{
    uint32_t idx;
    if (!rt || !ev)
        return;

    if (rt->ev_count >= WPE_EV_CAP) {
        g_free(rt->ring[rt->ev_head].str0);
        g_free(rt->ring[rt->ev_head].str1);
        rt->ring[rt->ev_head].str0 = NULL;
        rt->ring[rt->ev_head].str1 = NULL;
        rt->ev_head = (rt->ev_head + 1) % WPE_EV_CAP;
        rt->ev_count--;
    }

    idx = (rt->ev_head + rt->ev_count) % WPE_EV_CAP;
    rt->ring[idx].ev = *ev;
    rt->ring[idx].str0 = s0 ? g_strdup(s0) : NULL;
    rt->ring[idx].str1 = s1 ? g_strdup(s1) : NULL;
    rt->ev_count++;
}

ViewSlot *
rt_find_view(EngineRuntime *rt, uint64_t vid)
{
    guint i;
    if (!rt || vid == 0 || !rt->views)
        return NULL;
    for (i = 0; i < rt->views->len; ++i) {
        ViewSlot *s = (ViewSlot *)g_ptr_array_index(rt->views, i);
        if (s && s->id == vid)
            return s;
    }
    return NULL;
}

ViewSlot *
rt_find_view_by_webkit(EngineRuntime *rt, WebKitWebView *wv)
{
    guint i;
    if (!rt || !wv || !rt->views)
        return NULL;
    for (i = 0; i < rt->views->len; ++i) {
        ViewSlot *s = (ViewSlot *)g_ptr_array_index(rt->views, i);
        if (s && s->view == wv)
            return s;
    }
    return NULL;
}

uint64_t
rt_store_policy(EngineRuntime *rt, WebKitPolicyDecision *d)
{
    PendingPolicy entry;
    entry.id = rt->next_id++;
    entry.decision = g_object_ref(d);
    g_array_append_val(rt->policies, entry);
    return entry.id;
}

uint64_t
rt_store_perm(EngineRuntime *rt, WebKitPermissionRequest *r)
{
    PendingPerm entry;
    entry.id = rt->next_id++;
    entry.request = g_object_ref(r);
    g_array_append_val(rt->perms, entry);
    return entry.id;
}

/* Runtime lifecycle and unified GLib + POSIX poll */

EngineRuntime *
impl_engine_rt_new(void)
{
    WPEDisplay *display;
    WPESettings *settings;
    EngineRuntime *rt;

    setup_wpe_bundle_env();
    display = embed_display_new();
    if (!display)
        return NULL;

    if (!wpe_display_connect(display, NULL)) {
        g_object_unref(display);
        return NULL;
    }

    wpe_display_set_primary(display);
    wpe_display_set_available_input_devices(
        display,
        WPE_AVAILABLE_INPUT_DEVICE_MOUSE | WPE_AVAILABLE_INPUT_DEVICE_KEYBOARD);

    settings = wpe_display_get_settings(display);
    if (settings) {
        wpe_settings_set_boolean(settings,
                                 WPE_SETTING_CREATE_VIEWS_WITH_A_TOPLEVEL,
                                 FALSE, WPE_SETTINGS_SOURCE_APPLICATION, NULL);
    }

    rt = g_new0(EngineRuntime, 1);
    rt->display = display;
    rt->next_id = 1;
    rt->views = g_ptr_array_new();
    rt->policies = g_array_new(FALSE, TRUE, sizeof(PendingPolicy));
    rt->perms = g_array_new(FALSE, TRUE, sizeof(PendingPerm));
    return rt;
}

void
impl_engine_rt_free(EngineRuntime *rt)
{
    guint i;
    if (!rt)
        return;

    if (rt->filter_cancel) {
        g_cancellable_cancel(rt->filter_cancel);
        g_clear_object(&rt->filter_cancel);
    }
    g_clear_object(&rt->filter_store);
    g_free(rt->filter_store_dir);

    while (rt->views->len > 0) {
        ViewSlot *s = (ViewSlot *)g_ptr_array_remove_index_fast(rt->views, 0);
        free_view_slot(s);
    }
    g_ptr_array_free(rt->views, TRUE);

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

    for (i = 0; i < WPE_EV_CAP; ++i) {
        g_free(rt->ring[i].str0);
        g_free(rt->ring[i].str1);
    }
    g_free(rt->cur_str0);
    g_free(rt->cur_str1);
    g_free(rt->g_fds);
    g_free(rt->p_fds);
    g_clear_object(&rt->display);
    g_free(rt);
}

const char *
impl_engine_rt_name(EngineRuntime *rt)
{
    (void)rt;
    return "wpe";
}

uint64_t
impl_engine_rt_poll_step(EngineRuntime *rt, const int32_t *extra_fds,
                         size_t n_fds, int32_t timeout_ms)
{
    GMainContext *ctx;
    gboolean acquired;
    gint max_prio = 0;
    gboolean ready;
    gint glib_timeout = -1;
    gint n_glib;
    int eff_timeout;
    size_t n_ext;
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
        n_glib = g_main_context_query(ctx, max_prio, &glib_timeout,
                                      rt->g_fds, rt->g_fds_cap);
        if (n_glib <= rt->g_fds_cap)
            break;
        rt->g_fds_cap = n_glib + 16;
        rt->g_fds = g_realloc(rt->g_fds, (size_t)rt->g_fds_cap * sizeof(GPollFD));
    }

    if (ready || rt->ev_count > 0) {
        eff_timeout = 0;
    } else if (glib_timeout < 0) {
        eff_timeout = timeout_ms;
    } else if (timeout_ms < 0) {
        eff_timeout = glib_timeout;
    } else {
        eff_timeout = (glib_timeout < timeout_ms) ? glib_timeout : timeout_ms;
    }

    n_ext = (extra_fds && n_fds > 0) ? n_fds : 0;
    if (n_ext > WPE_MAX_EXT_FDS)
        n_ext = WPE_MAX_EXT_FDS;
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
impl_engine_rt_next_event(EngineRuntime *rt, EngineEvent *out_ev)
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

    rt->ev_head = (rt->ev_head + 1) % WPE_EV_CAP;
    rt->ev_count--;
    return 1;
}

const char *
impl_engine_rt_event_str0(EngineRuntime *rt)
{
    return (rt && rt->cur_str0) ? rt->cur_str0 : "";
}

const char *
impl_engine_rt_event_str1(EngineRuntime *rt)
{
    return (rt && rt->cur_str1) ? rt->cur_str1 : "";
}

/* Exported plugin vtable */

static const EngineVtable k_engine_vtable = {
    .abi_version                     = ENGINE_ABI_VERSION,
    .engine_rt_new                   = impl_engine_rt_new,
    .engine_rt_free                  = impl_engine_rt_free,
    .engine_rt_name                  = impl_engine_rt_name,
    .engine_rt_poll_step             = impl_engine_rt_poll_step,
    .engine_rt_next_event            = impl_engine_rt_next_event,
    .engine_rt_event_str0            = impl_engine_rt_event_str0,
    .engine_rt_event_str1            = impl_engine_rt_event_str1,
    .engine_view_create              = impl_engine_view_create,
    .engine_view_resize              = impl_engine_view_resize,
    .engine_view_set_focus           = impl_engine_view_set_focus,
    .engine_view_destroy             = impl_engine_view_destroy,
    .engine_view_page_id             = impl_engine_view_page_id,
    .engine_input_key                = impl_engine_input_key,
    .engine_input_pointer_move       = impl_engine_input_pointer_move,
    .engine_input_pointer_button     = impl_engine_input_pointer_button,
    .engine_input_pointer_leave      = impl_engine_input_pointer_leave,
    .engine_input_scroll             = impl_engine_input_scroll,
    .engine_frame_acquire            = impl_engine_frame_acquire,
    .engine_frame_copy_shm           = impl_engine_frame_copy_shm,
    .engine_frame_release            = impl_engine_frame_release,
    .engine_view_load_uri            = impl_engine_view_load_uri,
    .engine_view_load_alternate_html = impl_engine_view_load_alternate_html,
    .engine_view_get_uri             = impl_engine_view_get_uri,
    .engine_view_reload              = impl_engine_view_reload,
    .engine_view_stop_loading        = impl_engine_view_stop_loading,
    .engine_view_go_back             = impl_engine_view_go_back,
    .engine_view_go_forward          = impl_engine_view_go_forward,
    .engine_view_set_zoom            = impl_engine_view_set_zoom,
    .engine_view_get_zoom            = impl_engine_view_get_zoom,
    .engine_view_eval_js             = impl_engine_view_eval_js,
    .engine_view_set_background_color = impl_engine_view_set_background_color,
    .engine_view_clear_scripts       = impl_engine_view_clear_scripts,
    .engine_view_add_user_script     = impl_engine_view_add_user_script,
    .engine_view_clear_styles        = impl_engine_view_clear_styles,
    .engine_view_add_style           = impl_engine_view_add_style,
    .engine_view_find_search         = impl_engine_view_find_search,
    .engine_view_find_next           = impl_engine_view_find_next,
    .engine_view_find_prev           = impl_engine_view_find_prev,
    .engine_view_find_finish         = impl_engine_view_find_finish,
    .engine_view_find_text           = impl_engine_view_find_text,
    .engine_view_toggle_inspector    = impl_engine_view_toggle_inspector,
    .engine_set_bool_setting         = impl_engine_set_bool_setting,
    .engine_set_int_setting          = impl_engine_set_int_setting,
    .engine_set_str_setting          = impl_engine_set_str_setting,
    .engine_set_str_list_setting     = impl_engine_set_str_list_setting,
    .engine_set_user_agent           = impl_engine_set_user_agent,
    .engine_set_dark_mode            = impl_engine_set_dark_mode,
    .engine_set_cookie_policy        = impl_engine_set_cookie_policy,
    .engine_set_tls_strict           = impl_engine_set_tls_strict,
    .engine_set_cache_model          = impl_engine_set_cache_model,
    .engine_set_proxy                = impl_engine_set_proxy,
    .engine_set_itp                  = impl_engine_set_itp,
    .engine_allow_tls_cert_file      = impl_engine_allow_tls_cert_file,
    .engine_get_tls_info             = impl_engine_get_tls_info,
    .engine_get_tls_pem              = impl_engine_get_tls_pem,
    .engine_clear_failed_cert        = impl_engine_clear_failed_cert,
    .engine_policy_respond           = impl_engine_policy_respond,
    .engine_permission_respond       = impl_engine_permission_respond,
    .engine_view_set_content_filter  = impl_engine_view_set_content_filter,
    .engine_view_clear_content_filters = impl_engine_view_clear_content_filters,
};

const EngineVtable *
engine_impl_vtable(void)
{
    return &k_engine_vtable;
}
