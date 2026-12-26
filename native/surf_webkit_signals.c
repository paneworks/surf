#include "surf_webkit_internal.h"

#include <string.h>

static uint32_t
map_nav_type(WebKitNavigationType t)
{
    switch (t) {
    case WEBKIT_NAVIGATION_TYPE_LINK_CLICKED:     return SURF_NAV_LINK_CLICKED;
    case WEBKIT_NAVIGATION_TYPE_FORM_SUBMITTED:   return SURF_NAV_FORM_SUBMITTED;
    case WEBKIT_NAVIGATION_TYPE_BACK_FORWARD:     return SURF_NAV_BACK_FORWARD;
    case WEBKIT_NAVIGATION_TYPE_RELOAD:           return SURF_NAV_RELOAD;
    case WEBKIT_NAVIGATION_TYPE_FORM_RESUBMITTED: return SURF_NAV_FORM_RESUBMITTED;
    default:                                      return SURF_NAV_OTHER;
    }
}

static uint32_t
map_load_event(WebKitLoadEvent e)
{
    switch (e) {
    case WEBKIT_LOAD_STARTED:    return SURF_LOAD_STARTED;
    case WEBKIT_LOAD_REDIRECTED: return SURF_LOAD_REDIRECTED;
    case WEBKIT_LOAD_COMMITTED:  return SURF_LOAD_COMMITTED;
    case WEBKIT_LOAD_FINISHED:   return SURF_LOAD_FINISHED;
    default:                     return SURF_LOAD_FINISHED;
    }
}

static void
on_free_closure(gpointer data, GClosure *closure)
{
    (void)closure;
    g_free(data);
}

static void
push_slot_event(ClientSlot *slot, uint32_t kind, uint32_t code,
                const char *s0, const char *s1)
{
    SurfEvent ev = {0};
    ev.kind = kind;
    ev.code = code;
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, s0, s1);
}

/* WebKit view signal handlers */

static void
on_progress_changed(WebKitWebView *v, GParamSpec *ps, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    SurfEvent ev = {0};
    (void)ps;
    ev.kind = SURF_EV_PROGRESS;
    ev.ival = (int32_t)(webkit_web_view_get_estimated_load_progress(v) * 100.0);
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, NULL, NULL);
}

static void
on_title_changed(WebKitWebView *v, GParamSpec *ps, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    const char *title = webkit_web_view_get_title(v);
    (void)ps;
    push_slot_event(slot, SURF_EV_TITLE, 0, title ? title : "", NULL);
}

static gboolean
on_button_released(GtkWidget *w, GdkEvent *e, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    SurfRuntime *rt = slot->rt;
    uint32_t ctx;
    uint32_t mods;
    guint i;
    (void)w;

    if (!slot->mousepos)
        return FALSE;
    ctx = (uint32_t)webkit_hit_test_result_get_context(slot->mousepos);
    mods = SURF_CLEANMASK(e->button.state);

    for (i = 0; i < rt->btn_binds->len; ++i) {
        BtnBindEntry *b = &g_array_index(rt->btn_binds, BtnBindEntry, i);
        if ((ctx & b->target_mask) &&
            e->button.button == b->button &&
            mods == SURF_CLEANMASK(b->mod_mask)) {
            const char *s0 = NULL;
            const char *s1 = NULL;
            SurfEvent ev = {0};
            ev.kind = SURF_EV_BUTTON_MATCH;
            ev.code = b->bind_id;
            ev.flags = ctx;
            ev.ival = (int32_t)e->button.button;
            ev.client_id = slot->id;
            if (ctx & WEBKIT_HIT_TEST_RESULT_CONTEXT_LINK)
                s0 = webkit_hit_test_result_get_link_uri(slot->mousepos);
            else if (ctx & WEBKIT_HIT_TEST_RESULT_CONTEXT_IMAGE)
                s0 = webkit_hit_test_result_get_image_uri(slot->mousepos);
            if (ctx & WEBKIT_HIT_TEST_RESULT_CONTEXT_MEDIA)
                s1 = webkit_hit_test_result_get_media_uri(slot->mousepos);
            rt_push_event(rt, &ev, s0 ? s0 : "", s1 ? s1 : "");
            return b->stop_event ? TRUE : FALSE;
        }
    }
    return FALSE;
}

static void
on_close_view(WebKitWebView *v, gpointer data)
{
    (void)v;
    push_slot_event((ClientSlot *)data, SURF_EV_CLOSE_VIEW, 0, NULL, NULL);
}

static GtkWidget *
on_create_view(WebKitWebView *v, WebKitNavigationAction *a, gpointer data)
{
    ClientSlot *parent = (ClientSlot *)data;
    SurfRuntime *rt = parent->rt;
    WebKitNavigationType nt = webkit_navigation_action_get_navigation_type(a);
    ClientSlot *child;
    SurfEvent ev = {0};

    switch (nt) {
    case WEBKIT_NAVIGATION_TYPE_OTHER:
        if (webkit_navigation_action_is_user_gesture(a))
            return NULL;
        /* fallthrough */
    case WEBKIT_NAVIGATION_TYPE_LINK_CLICKED:
    case WEBKIT_NAVIGATION_TYPE_FORM_SUBMITTED:
    case WEBKIT_NAVIGATION_TYPE_BACK_FORWARD:
    case WEBKIT_NAVIGATION_TYPE_RELOAD:
    case WEBKIT_NAVIGATION_TYPE_FORM_RESUBMITTED:
        break;
    default:
        return NULL;
    }

    child = g_new0(ClientSlot, 1);
    child->id = rt->next_id++;
    child->rt = rt;
    child->view = WEBKIT_WEB_VIEW(webkit_web_view_new_with_related_view(v));
    g_object_ref_sink(child->view);
    child->context = webkit_web_view_get_context(child->view);
    g_ptr_array_add(rt->clients, child);
    connect_view_signals(child);

    ev.kind = SURF_EV_VIEW_CREATED;
    ev.client_id = child->id;
    ev.aux_id = parent->id;
    rt_push_event(rt, &ev, NULL, NULL);
    return GTK_WIDGET(child->view);
}

static gboolean
on_decide_policy(WebKitWebView *v, WebKitPolicyDecision *d,
                 WebKitPolicyDecisionType dt, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    SurfRuntime *rt = slot->rt;
    SurfEvent ev = {0};
    const char *s0 = "";
    const char *s1 = "";
    (void)v;

    ev.kind = SURF_EV_DECIDE_POLICY;
    ev.client_id = slot->id;
    ev.aux_id = rt_store_policy(rt, d);

    if (dt == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION ||
        dt == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) {
        WebKitNavigationPolicyDecision *nd = WEBKIT_NAVIGATION_POLICY_DECISION(d);
        WebKitNavigationAction *a = webkit_navigation_policy_decision_get_navigation_action(nd);
        WebKitURIRequest *req = webkit_navigation_action_get_request(a);
#if WEBKIT_CHECK_VERSION(2, 40, 0)
        const char *fname = webkit_navigation_action_get_frame_name(a);
#else
        const char *fname = webkit_navigation_policy_decision_get_frame_name(nd);
#endif
        ev.code = (dt == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION)
                  ? SURF_POLICY_NAVIGATION : SURF_POLICY_NEW_WINDOW;
        ev.ival = (int32_t)map_nav_type(webkit_navigation_action_get_navigation_type(a));
        if (fname) {
            ev.flags |= 1u;
            s1 = fname;
        }
        if (req) {
            const char *u = webkit_uri_request_get_uri(req);
            if (u)
                s0 = u;
        }
    } else if (dt == WEBKIT_POLICY_DECISION_TYPE_RESPONSE) {
        WebKitResponsePolicyDecision *rd = WEBKIT_RESPONSE_POLICY_DECISION(d);
        WebKitURIResponse *res = webkit_response_policy_decision_get_response(rd);
        ev.code = SURF_POLICY_RESPONSE;
        if (webkit_response_policy_decision_is_mime_type_supported(rd))
            ev.flags |= 2u;
        if (res) {
            const char *u = webkit_uri_response_get_uri(res);
            if (u)
                s0 = u;
        }
    } else {
        ev.code = SURF_POLICY_NAVIGATION;
    }

    rt_push_event(rt, &ev, s0, s1);
    return TRUE;
}

static void
on_insecure_content(WebKitWebView *v, WebKitInsecureContentEvent e, gpointer data)
{
    (void)v;
    push_slot_event((ClientSlot *)data, SURF_EV_INSECURE_CONTENT, (uint32_t)e, NULL, NULL);
}

static gboolean
on_load_failed_tls(WebKitWebView *v, gchar *uri, GTlsCertificate *cert,
                   GTlsCertificateFlags err, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    gchar *pem = NULL;
    SurfEvent ev = {0};
    (void)v;

    g_clear_object(&slot->failedcert);
    if (cert) {
        slot->failedcert = g_object_ref(cert);
        g_object_get(cert, "certificate-pem", &pem, NULL);
    }

    ev.kind = SURF_EV_TLS_FAILED;
    ev.flags = (uint32_t)err;
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, uri ? uri : "", pem ? pem : "");
    g_free(pem);
    return TRUE;
}

static void
on_load_changed(WebKitWebView *v, WebKitLoadEvent e, gpointer data)
{
    const char *uri = webkit_web_view_get_uri(v);
    push_slot_event((ClientSlot *)data, SURF_EV_LOAD_CHANGED,
                    map_load_event(e), uri ? uri : "", NULL);
}

static void
on_mouse_target_changed(WebKitWebView *v, WebKitHitTestResult *h,
                        guint modifiers, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    uint32_t hc = 0;
    const char *target = "";
    const char *media = "";
    SurfEvent ev = {0};
    (void)v;
    (void)modifiers;

    g_clear_object(&slot->mousepos);
    if (h) {
        slot->mousepos = g_object_ref(h);
        hc = (uint32_t)webkit_hit_test_result_get_context(h);
        if (hc & WEBKIT_HIT_TEST_RESULT_CONTEXT_LINK)
            target = webkit_hit_test_result_get_link_uri(h);
        else if (hc & WEBKIT_HIT_TEST_RESULT_CONTEXT_IMAGE)
            target = webkit_hit_test_result_get_image_uri(h);
        else if (hc & WEBKIT_HIT_TEST_RESULT_CONTEXT_MEDIA)
            target = webkit_hit_test_result_get_media_uri(h);
        if (hc & WEBKIT_HIT_TEST_RESULT_CONTEXT_MEDIA)
            media = webkit_hit_test_result_get_media_uri(h);
    }

    ev.kind = SURF_EV_MOUSE_TARGET;
    ev.flags = hc;
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, target ? target : "", media ? media : "");
}

static gboolean
on_permission_requested(WebKitWebView *v, WebKitPermissionRequest *r, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    uint32_t kind = SURF_PERM_UNKNOWN;
    SurfEvent ev = {0};
    (void)v;

    if (WEBKIT_IS_GEOLOCATION_PERMISSION_REQUEST(r)) {
        kind = SURF_PERM_GEOLOCATION;
    } else if (WEBKIT_IS_USER_MEDIA_PERMISSION_REQUEST(r)) {
        WebKitUserMediaPermissionRequest *um = WEBKIT_USER_MEDIA_PERMISSION_REQUEST(r);
        if (webkit_user_media_permission_is_for_audio_device(um))
            kind = SURF_PERM_AUDIO;
        else if (webkit_user_media_permission_is_for_video_device(um))
            kind = SURF_PERM_VIDEO;
        else
            return FALSE;
    } else {
        return FALSE;
    }

    ev.kind = SURF_EV_PERMISSION_REQ;
    ev.code = kind;
    ev.client_id = slot->id;
    ev.aux_id = rt_store_perm(slot->rt, r);
    rt_push_event(slot->rt, &ev, NULL, NULL);
    return TRUE;
}

static void
on_ready_to_show(WebKitWebView *v, gpointer data)
{
    (void)v;
    push_slot_event((ClientSlot *)data, SURF_EV_READY_TO_SHOW, 0, NULL, NULL);
}

static void
on_web_process_terminated(WebKitWebView *v, WebKitWebProcessTerminationReason r,
                          gpointer data)
{
    uint32_t code = SURF_TERM_BY_API;
    (void)v;
    if (r == WEBKIT_WEB_PROCESS_CRASHED)
        code = SURF_TERM_CRASHED;
    else if (r == WEBKIT_WEB_PROCESS_EXCEEDED_MEMORY_LIMIT)
        code = SURF_TERM_EXCEEDED_MEMORY;
    push_slot_event((ClientSlot *)data, SURF_EV_WEB_PROC_TERMINATED, code, NULL, NULL);
}

static void
on_download_response(WebKitDownload *d, GParamSpec *ps, gpointer data)
{
    DownloadCbData *cb = (DownloadCbData *)data;
    WebKitURIResponse *res = webkit_download_get_response(d);
    const char *uri = res ? webkit_uri_response_get_uri(res) : "";
    const char *referer = impl_surf_view_get_uri(cb->rt, cb->cid);
    SurfEvent ev = {0};
    (void)ps;

    ev.kind = SURF_EV_DOWNLOAD;
    ev.client_id = cb->cid;
    rt_push_event(cb->rt, &ev, uri ? uri : "", referer ? referer : "");
    webkit_download_cancel(d);
}

void
on_download_started(WebKitWebContext *wc, WebKitDownload *d, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    DownloadCbData *cb = g_new0(DownloadCbData, 1);
    (void)wc;
    cb->rt = slot->rt;
    cb->cid = slot->id;
    g_signal_connect_data(G_OBJECT(d), "notify::response",
                          G_CALLBACK(on_download_response), cb,
                          on_free_closure, 0);
}

/* Window and clipboard signal handlers */

void
on_destroy_win(GtkWidget *w, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    (void)w;
    slot->win = NULL;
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
    push_slot_event(slot, SURF_EV_DESTROY_WIN, 0, NULL, NULL);
}

gboolean
on_win_event(GtkWidget *w, GdkEvent *e, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    SurfRuntime *rt = slot->rt;
    (void)w;

    switch (e->type) {
    case GDK_ENTER_NOTIFY:
        push_slot_event(slot, SURF_EV_ENTER_NOTIFY, 0, NULL, NULL);
        break;
    case GDK_LEAVE_NOTIFY:
        push_slot_event(slot, SURF_EV_LEAVE_NOTIFY, 0, NULL, NULL);
        break;
    case GDK_KEY_PRESS:
        if (slot->omni_open) {
            if (e->key.keyval == GDK_KEY_Escape &&
                (!slot->omni_entry || !gtk_widget_has_focus(slot->omni_entry))) {
                omnibar_close_local(slot);
                push_slot_event(slot, SURF_EV_OMNIBAR_CANCEL, slot->omni_mode, NULL, NULL);
                return TRUE;
            }
            return FALSE;
        }
        if (!rt->kiosk_mode) {
            uint32_t kv = gdk_keyval_to_lower(e->key.keyval);
            uint32_t mods = SURF_CLEANMASK(e->key.state);
            guint i;
            for (i = 0; i < rt->key_binds->len; ++i) {
                KeyBindEntry *kb = &g_array_index(rt->key_binds, KeyBindEntry, i);
                if (kb->keyval == kv && SURF_CLEANMASK(kb->mod_mask) == mods) {
                    push_slot_event(slot, SURF_EV_KEY_MATCH, kb->bind_id, NULL, NULL);
                    return TRUE;
                }
            }
        }
        break;
    case GDK_WINDOW_STATE:
        if (e->window_state.changed_mask & GDK_WINDOW_STATE_FULLSCREEN) {
            uint32_t fs = (e->window_state.new_window_state & GDK_WINDOW_STATE_FULLSCREEN)
                          ? 1u : 0u;
            push_slot_event(slot, SURF_EV_WINDOW_STATE, fs, NULL, NULL);
        }
        break;
    default:
        break;
    }
    return FALSE;
}

void
on_clipboard_text(GtkClipboard *cb, const gchar *text, gpointer data)
{
    ClipboardCbData *req = (ClipboardCbData *)data;
    (void)cb;
    if (text) {
        SurfEvent ev = {0};
        ev.kind = SURF_EV_CLIPBOARD_TEXT;
        ev.flags = 1u;
        ev.client_id = req->cid;
        rt_push_event(req->rt, &ev, text, NULL);
    }
    g_free(req);
}

void
connect_view_signals(ClientSlot *slot)
{
    GObject *v = G_OBJECT(slot->view);
    g_signal_connect(v, "notify::estimated-load-progress", G_CALLBACK(on_progress_changed), slot);
    g_signal_connect(v, "notify::title",                   G_CALLBACK(on_title_changed), slot);
    g_signal_connect(v, "button-release-event",            G_CALLBACK(on_button_released), slot);
    g_signal_connect(v, "close",                           G_CALLBACK(on_close_view), slot);
    g_signal_connect(v, "create",                          G_CALLBACK(on_create_view), slot);
    g_signal_connect(v, "decide-policy",                   G_CALLBACK(on_decide_policy), slot);
    g_signal_connect(v, "insecure-content-detected",       G_CALLBACK(on_insecure_content), slot);
    g_signal_connect(v, "load-failed-with-tls-errors",     G_CALLBACK(on_load_failed_tls), slot);
    g_signal_connect(v, "load-changed",                    G_CALLBACK(on_load_changed), slot);
    g_signal_connect(v, "mouse-target-changed",            G_CALLBACK(on_mouse_target_changed), slot);
    g_signal_connect(v, "permission-request",              G_CALLBACK(on_permission_requested), slot);
    g_signal_connect(v, "ready-to-show",                   G_CALLBACK(on_ready_to_show), slot);
    g_signal_connect(v, "web-process-terminated",          G_CALLBACK(on_web_process_terminated), slot);
}
