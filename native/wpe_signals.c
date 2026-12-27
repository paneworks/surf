#include "wpe_internal.h"

static uint32_t
map_nav_type(WebKitNavigationType t)
{
    switch (t) {
    case WEBKIT_NAVIGATION_TYPE_LINK_CLICKED:     return ENGINE_NAV_LINK_CLICKED;
    case WEBKIT_NAVIGATION_TYPE_FORM_SUBMITTED:   return ENGINE_NAV_FORM_SUBMITTED;
    case WEBKIT_NAVIGATION_TYPE_BACK_FORWARD:     return ENGINE_NAV_BACK_FORWARD;
    case WEBKIT_NAVIGATION_TYPE_RELOAD:           return ENGINE_NAV_RELOAD;
    case WEBKIT_NAVIGATION_TYPE_FORM_RESUBMITTED: return ENGINE_NAV_FORM_RESUBMITTED;
    default:                                      return ENGINE_NAV_OTHER;
    }
}

static uint32_t
map_load_event(WebKitLoadEvent e)
{
    switch (e) {
    case WEBKIT_LOAD_STARTED:    return ENGINE_LOAD_STARTED;
    case WEBKIT_LOAD_REDIRECTED: return ENGINE_LOAD_REDIRECTED;
    case WEBKIT_LOAD_COMMITTED:  return ENGINE_LOAD_COMMITTED;
    case WEBKIT_LOAD_FINISHED:   return ENGINE_LOAD_FINISHED;
    default:                     return ENGINE_LOAD_FINISHED;
    }
}

static void
on_free_closure(gpointer data, GClosure *closure)
{
    (void)closure;
    g_free(data);
}

static void
push_slot_event(ViewSlot *slot, uint32_t kind, uint32_t code,
                const char *s0, const char *s1)
{
    EngineEvent ev = {0};
    ev.kind = kind;
    ev.code = code;
    ev.view_id = slot->id;
    rt_push_event(slot->rt, &ev, s0, s1);
}

/* WebKitWebView signal handlers */

static void
on_progress_changed(WebKitWebView *v, GParamSpec *ps, gpointer data)
{
    ViewSlot *slot = (ViewSlot *)data;
    EngineEvent ev = {0};
    (void)ps;
    ev.kind = ENGINE_EV_PROGRESS;
    ev.ival = (int32_t)(webkit_web_view_get_estimated_load_progress(v) * 100.0);
    ev.view_id = slot->id;
    rt_push_event(slot->rt, &ev, NULL, NULL);
}

static void
on_title_changed(WebKitWebView *v, GParamSpec *ps, gpointer data)
{
    ViewSlot *slot = (ViewSlot *)data;
    const char *title = webkit_web_view_get_title(v);
    (void)ps;
    push_slot_event(slot, ENGINE_EV_TITLE, 0, title ? title : "", NULL);
}

static void
on_close_view(WebKitWebView *v, gpointer data)
{
    (void)v;
    push_slot_event((ViewSlot *)data, ENGINE_EV_CLOSE_VIEW, 0, NULL, NULL);
}

static WebKitWebView *
on_create_view(WebKitWebView *v, WebKitNavigationAction *a, gpointer data)
{
    ViewSlot *parent = (ViewSlot *)data;
    EngineRuntime *rt = parent->rt;
    WebKitNavigationType nt = webkit_navigation_action_get_navigation_type(a);
    WebKitWebView *child_view;
    ViewSlot *child;
    EngineEvent ev = {0};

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

    child_view = WEBKIT_WEB_VIEW(g_object_new(
        WEBKIT_TYPE_WEB_VIEW,
        "display", rt->display,
        "related-view", v,
        NULL));
    child = setup_view_slot(rt, child_view, parent->width, parent->height,
                            parent->scale, 0u);
    if (!child) {
        g_object_unref(child_view);
        return NULL;
    }

    ev.kind = ENGINE_EV_VIEW_CREATED;
    ev.view_id = child->id;
    ev.aux_id = parent->id;
    rt_push_event(rt, &ev, NULL, NULL);
    return child->view;
}

static gboolean
on_decide_policy(WebKitWebView *v, WebKitPolicyDecision *d,
                 WebKitPolicyDecisionType dt, gpointer data)
{
    ViewSlot *slot = (ViewSlot *)data;
    EngineRuntime *rt = slot->rt;
    EngineEvent ev = {0};
    const char *s0 = "";
    const char *s1 = "";
    (void)v;

    ev.kind = ENGINE_EV_DECIDE_POLICY;
    ev.view_id = slot->id;
    ev.aux_id = rt_store_policy(rt, d);

    if (dt == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION ||
        dt == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) {
        WebKitNavigationPolicyDecision *nd = WEBKIT_NAVIGATION_POLICY_DECISION(d);
        WebKitNavigationAction *a = webkit_navigation_policy_decision_get_navigation_action(nd);
        WebKitURIRequest *req = webkit_navigation_action_get_request(a);
        const char *fname = webkit_navigation_action_get_frame_name(a);
        ev.code = (dt == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION)
                  ? ENGINE_POLICY_NAVIGATION : ENGINE_POLICY_NEW_WINDOW;
        ev.ival = (int32_t)map_nav_type(webkit_navigation_action_get_navigation_type(a));
        if (fname) {
            ev.flags |= ENGINE_POLICY_HAS_FRAME_NAME;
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
        ev.code = ENGINE_POLICY_RESPONSE;
        if (webkit_response_policy_decision_is_mime_type_supported(rd))
            ev.flags |= ENGINE_POLICY_MIME_SUPPORTED;
        if (res) {
            const char *u = webkit_uri_response_get_uri(res);
            if (u)
                s0 = u;
        }
    } else {
        ev.code = ENGINE_POLICY_NAVIGATION;
    }

    rt_push_event(rt, &ev, s0, s1);
    return TRUE;
}

static void
on_insecure_content(WebKitWebView *v, WebKitInsecureContentEvent e, gpointer data)
{
    (void)v;
    push_slot_event((ViewSlot *)data, ENGINE_EV_INSECURE_CONTENT,
                    (uint32_t)e, NULL, NULL);
}

static gboolean
on_load_failed_tls(WebKitWebView *v, gchar *uri, GTlsCertificate *cert,
                   GTlsCertificateFlags err, gpointer data)
{
    ViewSlot *slot = (ViewSlot *)data;
    gchar *pem = NULL;
    EngineEvent ev = {0};
    (void)v;

    g_clear_object(&slot->failedcert);
    if (cert) {
        slot->failedcert = g_object_ref(cert);
        g_object_get(cert, "certificate-pem", &pem, NULL);
    }

    ev.kind = ENGINE_EV_TLS_FAILED;
    ev.flags = (uint32_t)err;
    ev.view_id = slot->id;
    rt_push_event(slot->rt, &ev, uri ? uri : "", pem ? pem : "");
    g_free(pem);
    return TRUE;
}

static void
on_load_changed(WebKitWebView *v, WebKitLoadEvent e, gpointer data)
{
    const char *uri = webkit_web_view_get_uri(v);
    push_slot_event((ViewSlot *)data, ENGINE_EV_LOAD_CHANGED,
                    map_load_event(e), uri ? uri : "", NULL);
}

static void
on_mouse_target_changed(WebKitWebView *v, WebKitHitTestResult *h,
                        guint modifiers, gpointer data)
{
    ViewSlot *slot = (ViewSlot *)data;
    uint32_t hc = 0;
    const char *target = "";
    const char *media = "";
    EngineEvent ev = {0};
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

    ev.kind = ENGINE_EV_MOUSE_TARGET;
    ev.flags = hc;
    ev.view_id = slot->id;
    rt_push_event(slot->rt, &ev, target ? target : "", media ? media : "");
}

static gboolean
on_permission_requested(WebKitWebView *v, WebKitPermissionRequest *r, gpointer data)
{
    ViewSlot *slot = (ViewSlot *)data;
    uint32_t kind = ENGINE_PERM_UNKNOWN;
    EngineEvent ev = {0};
    (void)v;

    if (WEBKIT_IS_GEOLOCATION_PERMISSION_REQUEST(r)) {
        kind = ENGINE_PERM_GEOLOCATION;
    } else if (WEBKIT_IS_USER_MEDIA_PERMISSION_REQUEST(r)) {
        WebKitUserMediaPermissionRequest *um = WEBKIT_USER_MEDIA_PERMISSION_REQUEST(r);
        if (webkit_user_media_permission_is_for_audio_device(um))
            kind = ENGINE_PERM_AUDIO;
        else if (webkit_user_media_permission_is_for_video_device(um))
            kind = ENGINE_PERM_VIDEO;
        else
            return FALSE;
    } else {
        return FALSE;
    }

    ev.kind = ENGINE_EV_PERMISSION_REQ;
    ev.code = kind;
    ev.view_id = slot->id;
    ev.aux_id = rt_store_perm(slot->rt, r);
    rt_push_event(slot->rt, &ev, NULL, NULL);
    return TRUE;
}

static void
on_ready_to_show(WebKitWebView *v, gpointer data)
{
    (void)v;
    push_slot_event((ViewSlot *)data, ENGINE_EV_READY_TO_SHOW, 0, NULL, NULL);
}

static void
on_web_process_terminated(WebKitWebView *v, WebKitWebProcessTerminationReason r,
                          gpointer data)
{
    uint32_t code = ENGINE_TERM_BY_API;
    (void)v;
    if (r == WEBKIT_WEB_PROCESS_CRASHED)
        code = ENGINE_TERM_CRASHED;
    else if (r == WEBKIT_WEB_PROCESS_EXCEEDED_MEMORY_LIMIT)
        code = ENGINE_TERM_EXCEEDED_MEMORY;
    push_slot_event((ViewSlot *)data, ENGINE_EV_WEB_PROC_TERMINATED, code, NULL, NULL);
}

/* NetworkSession download signal */

static void
on_download_response(WebKitDownload *d, GParamSpec *ps, gpointer data)
{
    DownloadCbData *cb = (DownloadCbData *)data;
    WebKitURIResponse *res = webkit_download_get_response(d);
    const char *uri = res ? webkit_uri_response_get_uri(res) : "";
    const char *referer = impl_engine_view_get_uri(cb->rt, cb->vid);
    EngineEvent ev = {0};
    (void)ps;

    ev.kind = ENGINE_EV_DOWNLOAD;
    ev.view_id = cb->vid;
    rt_push_event(cb->rt, &ev, uri ? uri : "", referer ? referer : "");
    webkit_download_cancel(d);
}

void
on_download_started(WebKitNetworkSession *sess, WebKitDownload *d, gpointer data)
{
    ViewSlot *owner = (ViewSlot *)data;
    WebKitWebView *dwv = webkit_download_get_web_view(d);
    ViewSlot *target = dwv ? rt_find_view_by_webkit(owner->rt, dwv) : NULL;
    DownloadCbData *cb = g_new0(DownloadCbData, 1);
    (void)sess;

    cb->rt = owner->rt;
    cb->vid = target ? target->id : owner->id;
    g_signal_connect_data(G_OBJECT(d), "notify::response",
                          G_CALLBACK(on_download_response), cb,
                          on_free_closure, 0);
}

void
connect_view_signals(ViewSlot *slot)
{
    GObject *v = G_OBJECT(slot->view);
    g_signal_connect(v, "notify::estimated-load-progress", G_CALLBACK(on_progress_changed), slot);
    g_signal_connect(v, "notify::title",                   G_CALLBACK(on_title_changed), slot);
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
