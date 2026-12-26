#define _POSIX_C_SOURCE 200809L
#ifndef GCR_API_SUBJECT_TO_CHANGE
#define GCR_API_SUBJECT_TO_CHANGE
#endif

#include "surf_webkit_impl.h"

#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <gdk/gdk.h>
#include <gdk/gdkkeysyms.h>
#include <gcr/gcr.h>
#include <glib.h>
#include <gtk/gtk.h>
#include <pango/pango.h>
#include <webkit2/webkit2.h>

#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/gdkwayland.h>
#endif
#ifdef GDK_WINDOWING_X11
#include <gdk/gdkx.h>
#endif

#define SURF_EV_CAP      256
#define SURF_MAX_EXT_FDS 62
#define SURF_CLEANMASK(m) ((m) & (GDK_CONTROL_MASK | GDK_SHIFT_MASK | GDK_MOD1_MASK))

typedef struct EventSlot {
    SurfEvent ev;
    char     *str0;
    char     *str1;
} EventSlot;

typedef struct KeyBindEntry {
    uint32_t bind_id;
    uint32_t mod_mask;
    uint32_t keyval;
} KeyBindEntry;

typedef struct BtnBindEntry {
    uint32_t bind_id;
    uint32_t target_mask;
    uint32_t mod_mask;
    uint32_t button;
    uint32_t stop_event;
} BtnBindEntry;

typedef struct ClientSlot {
    uint64_t            id;
    SurfRuntime        *rt;
    WebKitWebView      *view;
    GtkWidget          *win;
    GtkWidget          *overlay;
    GtkWidget          *progress_bar;
    GtkWidget          *status_pill;
    GtkWidget          *omni_backdrop;
    GtkWidget          *omni_box;
    GtkWidget          *omni_badge;
    GtkWidget          *omni_hint;
    GtkWidget          *omni_entry;
    GtkWidget          *omni_scroll;
    GtkWidget          *omni_list;
    uint32_t            omni_open;
    uint32_t            omni_mode;
    uint32_t            omni_suppress_change;
    WebKitWebContext   *context;
    WebKitHitTestResult *mousepos;
    GTlsCertificate    *cert;
    GTlsCertificate    *failedcert;
} ClientSlot;

typedef struct PendingPolicy {
    uint64_t              id;
    WebKitPolicyDecision *decision;
} PendingPolicy;

typedef struct PendingPerm {
    uint64_t                 id;
    WebKitPermissionRequest *request;
} PendingPerm;

typedef struct DownloadCbData {
    SurfRuntime *rt;
    uint64_t     cid;
} DownloadCbData;

typedef struct ClipboardCbData {
    SurfRuntime *rt;
    uint64_t     cid;
} ClipboardCbData;

struct SurfRuntime {
    uint32_t       backend_kind;
    uint32_t       kiosk_mode;
    uint64_t       next_id;

    EventSlot      ring[SURF_EV_CAP];
    uint32_t       ev_head;
    uint32_t       ev_count;
    char          *cur_str0;
    char          *cur_str1;

    GPtrArray     *clients;
    GArray        *policies;
    GArray        *perms;
    GArray        *key_binds;
    GArray        *btn_binds;

    GPollFD       *g_fds;
    int            g_fds_cap;
    struct pollfd *p_fds;
    int            p_fds_cap;

    GtkCssProvider *css_provider;
};

/* Event ring buffer helpers */

static void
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

static ClientSlot *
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

static uint64_t
rt_store_policy(SurfRuntime *rt, WebKitPolicyDecision *d)
{
    PendingPolicy entry;
    entry.id = rt->next_id++;
    entry.decision = g_object_ref(d);
    g_array_append_val(rt->policies, entry);
    return entry.id;
}

static uint64_t
rt_store_perm(SurfRuntime *rt, WebKitPermissionRequest *r)
{
    PendingPerm entry;
    entry.id = rt->next_id++;
    entry.request = g_object_ref(r);
    g_array_append_val(rt->perms, entry);
    return entry.id;
}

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

static void connect_view_signals(ClientSlot *slot);
static const char *impl_surf_view_get_uri(SurfRuntime *rt, uint64_t cid);

/* GTK and WebKit signal handlers */

static void
on_progress_changed(WebKitWebView *v, GParamSpec *ps, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    SurfEvent ev;
    (void)ps;
    memset(&ev, 0, sizeof(ev));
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
    SurfEvent ev;
    (void)ps;
    memset(&ev, 0, sizeof(ev));
    ev.kind = SURF_EV_TITLE;
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, title ? title : "", NULL);
}

static gboolean
on_button_released(GtkWidget *w, GdkEvent *e, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    SurfRuntime *rt = slot->rt;
    uint32_t ctx = 0;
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
            SurfEvent ev;
            memset(&ev, 0, sizeof(ev));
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
    ClientSlot *slot = (ClientSlot *)data;
    SurfEvent ev;
    (void)v;
    memset(&ev, 0, sizeof(ev));
    ev.kind = SURF_EV_CLOSE_VIEW;
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, NULL, NULL);
}

static GtkWidget *
on_create_view(WebKitWebView *v, WebKitNavigationAction *a, gpointer data)
{
    ClientSlot *parent = (ClientSlot *)data;
    SurfRuntime *rt = parent->rt;
    WebKitNavigationType nt = webkit_navigation_action_get_navigation_type(a);
    ClientSlot *child;
    SurfEvent ev;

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

    memset(&ev, 0, sizeof(ev));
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
    SurfEvent ev;
    const char *s0 = "";
    const char *s1 = "";
    (void)v;

    memset(&ev, 0, sizeof(ev));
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
    ClientSlot *slot = (ClientSlot *)data;
    SurfEvent ev;
    (void)v;
    memset(&ev, 0, sizeof(ev));
    ev.kind = SURF_EV_INSECURE_CONTENT;
    ev.code = (uint32_t)e;
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, NULL, NULL);
}

static gboolean
on_load_failed_tls(WebKitWebView *v, gchar *uri, GTlsCertificate *cert,
                   GTlsCertificateFlags err, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    gchar *pem = NULL;
    SurfEvent ev;
    (void)v;

    g_clear_object(&slot->failedcert);
    if (cert) {
        slot->failedcert = g_object_ref(cert);
        g_object_get(cert, "certificate-pem", &pem, NULL);
    }

    memset(&ev, 0, sizeof(ev));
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
    ClientSlot *slot = (ClientSlot *)data;
    const char *uri = webkit_web_view_get_uri(v);
    SurfEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = SURF_EV_LOAD_CHANGED;
    ev.code = map_load_event(e);
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, uri ? uri : "", NULL);
}

static void
on_mouse_target_changed(WebKitWebView *v, WebKitHitTestResult *h,
                        guint modifiers, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    uint32_t hc = 0;
    const char *target = "";
    const char *media = "";
    SurfEvent ev;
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

    memset(&ev, 0, sizeof(ev));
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
    SurfEvent ev;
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

    memset(&ev, 0, sizeof(ev));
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
    ClientSlot *slot = (ClientSlot *)data;
    SurfEvent ev;
    (void)v;
    memset(&ev, 0, sizeof(ev));
    ev.kind = SURF_EV_READY_TO_SHOW;
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, NULL, NULL);
}

static void
on_web_process_terminated(WebKitWebView *v, WebKitWebProcessTerminationReason r,
                          gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    SurfEvent ev;
    (void)v;
    memset(&ev, 0, sizeof(ev));
    ev.kind = SURF_EV_WEB_PROC_TERMINATED;
    if (r == WEBKIT_WEB_PROCESS_CRASHED)
        ev.code = SURF_TERM_CRASHED;
    else if (r == WEBKIT_WEB_PROCESS_EXCEEDED_MEMORY_LIMIT)
        ev.code = SURF_TERM_EXCEEDED_MEMORY;
    else
        ev.code = SURF_TERM_BY_API;
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, NULL, NULL);
}

static void
on_download_response(WebKitDownload *d, GParamSpec *ps, gpointer data)
{
    DownloadCbData *cb = (DownloadCbData *)data;
    WebKitURIResponse *res = webkit_download_get_response(d);
    const char *uri = res ? webkit_uri_response_get_uri(res) : "";
    const char *referer = impl_surf_view_get_uri(cb->rt, cb->cid);
    SurfEvent ev;
    (void)ps;

    memset(&ev, 0, sizeof(ev));
    ev.kind = SURF_EV_DOWNLOAD;
    ev.client_id = cb->cid;
    rt_push_event(cb->rt, &ev, uri ? uri : "", referer ? referer : "");
    webkit_download_cancel(d);
}

static void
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

static void
omnibar_close_local(ClientSlot *slot)
{
    if (!slot)
        return;
    slot->omni_open = 0u;
    if (slot->omni_backdrop)
        gtk_widget_hide(slot->omni_backdrop);
    if (slot->view)
        gtk_widget_grab_focus(GTK_WIDGET(slot->view));
}

static void
omnibar_move_selection(ClientSlot *slot, int delta)
{
    GList *rows;
    guint n;
    GtkListBoxRow *sel;
    GtkListBoxRow *target;
    int cur;
    int next;

    if (!slot || !slot->omni_list)
        return;
    rows = gtk_container_get_children(GTK_CONTAINER(slot->omni_list));
    n = g_list_length(rows);
    g_list_free(rows);
    if (n == 0)
        return;

    sel = gtk_list_box_get_selected_row(GTK_LIST_BOX(slot->omni_list));
    cur = sel ? gtk_list_box_row_get_index(sel) : -1;
    if (cur < 0)
        next = (delta > 0) ? 0 : (int)n - 1;
    else
        next = (cur + delta + (int)n) % (int)n;

    target = gtk_list_box_get_row_at_index(GTK_LIST_BOX(slot->omni_list), next);
    if (!target)
        return;

    gtk_list_box_select_row(GTK_LIST_BOX(slot->omni_list), target);
    if (slot->omni_scroll) {
        GtkAdjustment *vadj = gtk_scrolled_window_get_vadjustment(
            GTK_SCROLLED_WINDOW(slot->omni_scroll));
        GtkAllocation alloc;
        if (vadj) {
            double val = gtk_adjustment_get_value(vadj);
            double page = gtk_adjustment_get_page_size(vadj);
            gtk_widget_get_allocation(GTK_WIDGET(target), &alloc);
            if (alloc.y < val)
                gtk_adjustment_set_value(vadj, (double)alloc.y);
            else if (alloc.y + alloc.height > val + page)
                gtk_adjustment_set_value(vadj, (double)(alloc.y + alloc.height) - page);
        }
    }
}

static gboolean
on_omni_backdrop_press(GtkWidget *w, GdkEventButton *e, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    SurfEvent ev;

    if (!slot || !slot->omni_open)
        return FALSE;
    if (e->window != gtk_widget_get_window(w))
        return FALSE;
    if (slot->omni_box) {
        GtkAllocation alloc;
        gint bx = 0;
        gint by = 0;
        gtk_widget_get_allocation(slot->omni_box, &alloc);
        if (gtk_widget_translate_coordinates(slot->omni_box, w, 0, 0, &bx, &by)) {
            if (e->x >= bx && e->x < bx + alloc.width &&
                e->y >= by && e->y < by + alloc.height)
                return TRUE;
        }
    }

    omnibar_close_local(slot);
    memset(&ev, 0, sizeof(ev));
    ev.kind = SURF_EV_OMNIBAR_CANCEL;
    ev.code = slot->omni_mode;
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, NULL, NULL);
    return TRUE;
}

static gboolean
on_omni_entry_key(GtkWidget *w, GdkEventKey *e, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    uint32_t kv;
    uint32_t kvl;
    uint32_t mods;
    SurfEvent ev;
    (void)w;

    if (!slot || !slot->omni_open)
        return FALSE;

    kv = e->keyval;
    kvl = gdk_keyval_to_lower(kv);
    mods = SURF_CLEANMASK(e->state);

    if (kv == GDK_KEY_Escape) {
        omnibar_close_local(slot);
        memset(&ev, 0, sizeof(ev));
        ev.kind = SURF_EV_OMNIBAR_CANCEL;
        ev.code = slot->omni_mode;
        ev.client_id = slot->id;
        rt_push_event(slot->rt, &ev, NULL, NULL);
        return TRUE;
    }

    if (kv == GDK_KEY_Down ||
        (kv == GDK_KEY_Tab && !(mods & GDK_SHIFT_MASK)) ||
        (mods == GDK_CONTROL_MASK && (kvl == GDK_KEY_j || kvl == GDK_KEY_n))) {
        omnibar_move_selection(slot, 1);
        return TRUE;
    }

    if (kv == GDK_KEY_Up ||
        kv == GDK_KEY_ISO_Left_Tab ||
        (kv == GDK_KEY_Tab && (mods & GDK_SHIFT_MASK)) ||
        (mods == GDK_CONTROL_MASK && (kvl == GDK_KEY_k || kvl == GDK_KEY_p))) {
        omnibar_move_selection(slot, -1);
        return TRUE;
    }

    if (kv == GDK_KEY_Return || kv == GDK_KEY_KP_Enter) {
        GtkListBoxRow *sel = slot->omni_list
                             ? gtk_list_box_get_selected_row(GTK_LIST_BOX(slot->omni_list))
                             : NULL;
        const char *txt = gtk_entry_get_text(GTK_ENTRY(slot->omni_entry));
        memset(&ev, 0, sizeof(ev));
        ev.kind = SURF_EV_OMNIBAR_SUBMIT;
        ev.code = slot->omni_mode;
        ev.ival = sel ? (int32_t)gtk_list_box_row_get_index(sel) : -1;
        ev.client_id = slot->id;
        rt_push_event(slot->rt, &ev, txt ? txt : "", NULL);
        return TRUE;
    }

    if (mods == GDK_CONTROL_MASK && kvl == GDK_KEY_l) {
        gtk_editable_select_region(GTK_EDITABLE(slot->omni_entry), 0, -1);
        return TRUE;
    }

    return FALSE;
}

static void
on_omni_entry_changed(GtkEditable *editable, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    const char *txt;
    SurfEvent ev;
    (void)editable;

    if (!slot || slot->omni_suppress_change || !slot->omni_open || !slot->omni_entry)
        return;

    txt = gtk_entry_get_text(GTK_ENTRY(slot->omni_entry));
    memset(&ev, 0, sizeof(ev));
    ev.kind = SURF_EV_OMNIBAR_CHANGED;
    ev.code = slot->omni_mode;
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, txt ? txt : "", NULL);
}

static void
on_omni_row_activated(GtkListBox *box, GtkListBoxRow *row, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    const char *txt;
    SurfEvent ev;
    (void)box;

    if (!slot || !slot->omni_open)
        return;

    txt = slot->omni_entry ? gtk_entry_get_text(GTK_ENTRY(slot->omni_entry)) : "";
    memset(&ev, 0, sizeof(ev));
    ev.kind = SURF_EV_OMNIBAR_SUBMIT;
    ev.code = slot->omni_mode;
    ev.ival = row ? (int32_t)gtk_list_box_row_get_index(row) : -1;
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, txt ? txt : "", NULL);
}

static void
on_destroy_win(GtkWidget *w, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    SurfEvent ev;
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
    memset(&ev, 0, sizeof(ev));
    ev.kind = SURF_EV_DESTROY_WIN;
    ev.client_id = slot->id;
    rt_push_event(slot->rt, &ev, NULL, NULL);
}

static gboolean
on_win_event(GtkWidget *w, GdkEvent *e, gpointer data)
{
    ClientSlot *slot = (ClientSlot *)data;
    SurfRuntime *rt = slot->rt;
    SurfEvent ev;
    (void)w;

    switch (e->type) {
    case GDK_ENTER_NOTIFY:
        memset(&ev, 0, sizeof(ev));
        ev.kind = SURF_EV_ENTER_NOTIFY;
        ev.client_id = slot->id;
        rt_push_event(rt, &ev, NULL, NULL);
        break;
    case GDK_LEAVE_NOTIFY:
        memset(&ev, 0, sizeof(ev));
        ev.kind = SURF_EV_LEAVE_NOTIFY;
        ev.client_id = slot->id;
        rt_push_event(rt, &ev, NULL, NULL);
        break;
    case GDK_KEY_PRESS:
        if (slot->omni_open) {
            if (e->key.keyval == GDK_KEY_Escape &&
                (!slot->omni_entry || !gtk_widget_has_focus(slot->omni_entry))) {
                omnibar_close_local(slot);
                memset(&ev, 0, sizeof(ev));
                ev.kind = SURF_EV_OMNIBAR_CANCEL;
                ev.code = slot->omni_mode;
                ev.client_id = slot->id;
                rt_push_event(rt, &ev, NULL, NULL);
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
                    memset(&ev, 0, sizeof(ev));
                    ev.kind = SURF_EV_KEY_MATCH;
                    ev.code = kb->bind_id;
                    ev.client_id = slot->id;
                    rt_push_event(rt, &ev, NULL, NULL);
                    return TRUE;
                }
            }
        }
        break;
    case GDK_WINDOW_STATE:
        if (e->window_state.changed_mask & GDK_WINDOW_STATE_FULLSCREEN) {
            memset(&ev, 0, sizeof(ev));
            ev.kind = SURF_EV_WINDOW_STATE;
            ev.code = (e->window_state.new_window_state & GDK_WINDOW_STATE_FULLSCREEN) ? 1u : 0u;
            ev.client_id = slot->id;
            rt_push_event(rt, &ev, NULL, NULL);
        }
        break;
    default:
        break;
    }
    return FALSE;
}

static void
on_clipboard_text(GtkClipboard *cb, const gchar *text, gpointer data)
{
    ClipboardCbData *req = (ClipboardCbData *)data;
    SurfEvent ev;
    (void)cb;
    if (text) {
        memset(&ev, 0, sizeof(ev));
        ev.kind = SURF_EV_CLIPBOARD_TEXT;
        ev.flags = 1u;
        ev.client_id = req->cid;
        rt_push_event(req->rt, &ev, text, NULL);
    }
    g_free(req);
}

static void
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

static void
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

/* Runtime lifecycle and unified GLib + POSIX poll */

static SurfRuntime *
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

static void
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

static uint32_t
impl_surf_rt_backend_kind(SurfRuntime *rt)
{
    return rt ? rt->backend_kind : SURF_BACKEND_OTHER;
}

static uint64_t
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

static uint32_t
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

static const char *
impl_surf_rt_event_str0(SurfRuntime *rt)
{
    return (rt && rt->cur_str0) ? rt->cur_str0 : "";
}

static const char *
impl_surf_rt_event_str1(SurfRuntime *rt)
{
    return (rt && rt->cur_str1) ? rt->cur_str1 : "";
}

/* Declarative key and mouse button match tables */

static void
impl_surf_rt_set_kiosk(SurfRuntime *rt, uint32_t enabled)
{
    if (rt)
        rt->kiosk_mode = enabled ? 1u : 0u;
}

static void
impl_surf_rt_clear_binds(SurfRuntime *rt)
{
    if (!rt)
        return;
    g_array_set_size(rt->key_binds, 0);
    g_array_set_size(rt->btn_binds, 0);
}

static void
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

static void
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

/* Client and window lifecycle */

static uint64_t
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

static void
impl_surf_client_show_window(SurfRuntime *rt, uint64_t cid,
                        const char *wm_class, const char *role,
                        int32_t width, int32_t height, uint32_t hide_bg)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    GtkWidget *win;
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

    slot->win = win;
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

static void
impl_surf_client_destroy_window(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->win)
        gtk_widget_destroy(slot->win);
}

static void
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

static uint64_t
impl_surf_client_page_id(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    return (slot && slot->view) ? webkit_web_view_get_page_id(slot->view) : 0;
}

static void
impl_surf_client_set_title(SurfRuntime *rt, uint64_t cid, const char *title)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->win)
        gtk_window_set_title(GTK_WINDOW(slot->win), title ? title : "");
}

static void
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

static void
impl_surf_client_sync_display(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->win) {
        GdkDisplay *dpy = gtk_widget_get_display(slot->win);
        if (dpy)
            gdk_display_sync(dpy);
    }
}

/* View navigation, scripts, styles, search, zoom, print, inspector */

static void
impl_surf_view_load_uri(SurfRuntime *rt, uint64_t cid, const char *uri)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view && uri)
        webkit_web_view_load_uri(slot->view, uri);
}

static void
impl_surf_view_load_alternate_html(SurfRuntime *rt, uint64_t cid,
                              const char *html, const char *content_uri)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_web_view_load_alternate_html(slot->view, html ? html : "",
                                            content_uri ? content_uri : "", NULL);
}

static const char *
impl_surf_view_get_uri(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    const char *uri;
    if (!slot || !slot->view)
        return "";
    uri = webkit_web_view_get_uri(slot->view);
    return uri ? uri : "";
}

static void
impl_surf_view_reload(SurfRuntime *rt, uint64_t cid, uint32_t bypass_cache)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (!slot || !slot->view)
        return;
    if (bypass_cache)
        webkit_web_view_reload_bypass_cache(slot->view);
    else
        webkit_web_view_reload(slot->view);
}

static void
impl_surf_view_stop_loading(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_web_view_stop_loading(slot->view);
}

static void
impl_surf_view_go_back(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_web_view_go_back(slot->view);
}

static void
impl_surf_view_go_forward(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_web_view_go_forward(slot->view);
}

static void
impl_surf_view_set_zoom(SurfRuntime *rt, uint64_t cid, double level)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_web_view_set_zoom_level(slot->view, level);
}

static double
impl_surf_view_get_zoom(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    return (slot && slot->view) ? webkit_web_view_get_zoom_level(slot->view) : 1.0;
}

static void
impl_surf_view_eval_js(SurfRuntime *rt, uint64_t cid, const char *script,
                  uint32_t isolated_world)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (!slot || !slot->view || !script || !script[0])
        return;
    webkit_web_view_evaluate_javascript(
        slot->view, script, -1,
        isolated_world ? "surf-internal" : NULL,
        NULL, NULL, NULL, NULL);
}

static void
impl_surf_view_clear_styles(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view) {
        webkit_user_content_manager_remove_all_style_sheets(
            webkit_web_view_get_user_content_manager(slot->view));
    }
}

static void
impl_surf_view_add_style(SurfRuntime *rt, uint64_t cid, const char *css)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    WebKitUserStyleSheet *sheet;
    if (!slot || !slot->view || !css || !css[0])
        return;
    sheet = webkit_user_style_sheet_new(
        css,
        WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES,
        WEBKIT_USER_STYLE_LEVEL_USER,
        NULL, NULL);
    webkit_user_content_manager_add_style_sheet(
        webkit_web_view_get_user_content_manager(slot->view), sheet);
    webkit_user_style_sheet_unref(sheet);
}

static void
impl_surf_view_find_search(SurfRuntime *rt, uint64_t cid, const char *text, uint32_t opts)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    guint32 wopts = 0;
    if (!slot || !slot->view)
        return;
    if (opts & SURF_FIND_CASE_INSENSITIVE)
        wopts |= WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE;
    if (opts & SURF_FIND_WRAP_AROUND)
        wopts |= WEBKIT_FIND_OPTIONS_WRAP_AROUND;
    webkit_find_controller_search(
        webkit_web_view_get_find_controller(slot->view),
        text ? text : "", wopts, G_MAXUINT);
}

static void
impl_surf_view_find_next(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_find_controller_search_next(webkit_web_view_get_find_controller(slot->view));
}

static void
impl_surf_view_find_prev(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_find_controller_search_previous(webkit_web_view_get_find_controller(slot->view));
}

static void
impl_surf_view_find_finish(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_find_controller_search_finish(webkit_web_view_get_find_controller(slot->view));
}

static const char *
impl_surf_view_find_text(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    const char *txt;
    if (!slot || !slot->view)
        return "";
    txt = webkit_find_controller_get_search_text(
        webkit_web_view_get_find_controller(slot->view));
    return txt ? txt : "";
}

static void
impl_surf_view_print(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    WebKitPrintOperation *op;
    if (!slot || !slot->view)
        return;
    op = webkit_print_operation_new(slot->view);
    webkit_print_operation_run_dialog(op, slot->win ? GTK_WINDOW(slot->win) : NULL);
    g_object_unref(op);
}

static void
impl_surf_view_toggle_inspector(SurfRuntime *rt, uint64_t cid, uint32_t allowed)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    WebKitWebInspector *insp;
    if (!slot || !slot->view)
        return;
    insp = webkit_web_view_get_inspector(slot->view);
    if (webkit_web_inspector_is_attached(insp))
        webkit_web_inspector_close(insp);
    else if (allowed)
        webkit_web_inspector_show(insp);
}

/* Settings, context, cookies, TLS, certificates, clipboard */

static void
impl_surf_set_bool_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id, uint32_t val)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    WebKitSettings *s;
    gboolean b = val ? TRUE : FALSE;
    if (!slot || !slot->view)
        return;
    s = webkit_web_view_get_settings(slot->view);

    switch (setting_id) {
    case SURF_SET_CARET_BROWSING:
        webkit_settings_set_enable_caret_browsing(s, b);
        break;
    case SURF_SET_DNS_PREFETCH:
        webkit_settings_set_enable_dns_prefetching(s, b);
        break;
    case SURF_SET_FILE_URLS_CROSS_ACCESS:
        webkit_settings_set_allow_file_access_from_file_urls(s, b);
        webkit_settings_set_allow_universal_access_from_file_urls(s, b);
        break;
    case SURF_SET_INSPECTOR:
        webkit_settings_set_enable_developer_extras(s, b);
        break;
    case SURF_SET_JAVASCRIPT:
        webkit_settings_set_enable_javascript_markup(s, b);
        break;
    case SURF_SET_STRICT_JAVASCRIPT:
        webkit_settings_set_enable_javascript(s, b);
        break;
    case SURF_SET_LOAD_IMAGES:
        webkit_settings_set_auto_load_images(s, b);
        break;
    case SURF_SET_MEDIA_MANUAL_PLAY:
        webkit_settings_set_media_playback_requires_user_gesture(s, b);
        break;
    case SURF_SET_SITE_QUIRKS:
        webkit_settings_set_enable_site_specific_quirks(s, b);
        break;
    case SURF_SET_SMOOTH_SCROLLING:
        webkit_settings_set_enable_smooth_scrolling(s, b);
        break;
    case SURF_SET_SPELL_CHECKING:
        webkit_web_context_set_spell_checking_enabled(slot->context, b);
        break;
    case SURF_SET_WEBGL:
        webkit_settings_set_enable_webgl(s, b);
        break;
    case SURF_SET_DISK_CACHE_HTML5:
        webkit_settings_set_enable_html5_database(s, b);
        webkit_settings_set_enable_html5_local_storage(s, b);
        break;
    case SURF_SET_HIDE_BACKGROUND: {
        GdkRGBA col = b ? (GdkRGBA){ 0.0, 0.0, 0.0, 0.0 }
                        : (GdkRGBA){ 1.0, 1.0, 1.0, 1.0 };
        webkit_web_view_set_background_color(slot->view, &col);
        break;
    }
    default:
        break;
    }
}

static void
impl_surf_set_int_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id, int32_t val)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    WebKitSettings *s;
    if (!slot || !slot->view)
        return;
    s = webkit_web_view_get_settings(slot->view);
    if (setting_id == SURF_SET_FONT_SIZE && val > 0)
        webkit_settings_set_default_font_size(s, (guint32)val);
}

static void
impl_surf_set_str_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id, const char *val)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    WebKitSettings *s;
    if (!slot || !slot->view || !val)
        return;
    s = webkit_web_view_get_settings(slot->view);
    if (setting_id == SURF_SET_DEFAULT_CHARSET)
        webkit_settings_set_default_charset(s, val);
}

static void
impl_surf_set_str_list_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id,
                          const char *joined_csv)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    gchar **parts = NULL;
    const gchar *empty_list[1] = { NULL };
    const gchar *const *langs = empty_list;
    gsize i;

    if (!slot || !slot->context)
        return;

    if (joined_csv && joined_csv[0]) {
        parts = g_strsplit(joined_csv, ",", -1);
        for (i = 0; parts[i]; ++i)
            g_strstrip(parts[i]);
        langs = (const gchar *const *)parts;
    }

    if (setting_id == SURF_SET_PREFERRED_LANGUAGES)
        webkit_web_context_set_preferred_languages(slot->context, langs);
    else if (setting_id == SURF_SET_SPELL_LANGUAGES)
        webkit_web_context_set_spell_checking_languages(slot->context, langs);

    if (parts)
        g_strfreev(parts);
}

static const char *
impl_surf_set_user_agent(SurfRuntime *rt, uint64_t cid, const char *full_ua,
                    uint32_t append_surf_ua, const char *version)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    WebKitSettings *s;
    const char *ua;
    if (!slot || !slot->view)
        return "";
    s = webkit_web_view_get_settings(slot->view);
    if (full_ua && full_ua[0]) {
        webkit_settings_set_user_agent(s, full_ua);
    } else if (append_surf_ua) {
        webkit_settings_set_user_agent_with_application_details(
            s, "Surf", (version && version[0]) ? version : "0.1.0");
    }
    ua = webkit_settings_get_user_agent(s);
    return ua ? ua : "";
}

static void
impl_surf_set_dark_mode(SurfRuntime *rt, uint32_t enabled)
{
    GtkSettings *gs;
    (void)rt;
    gs = gtk_settings_get_default();
    if (gs)
        g_object_set(gs, "gtk-application-prefer-dark-theme", enabled ? TRUE : FALSE, NULL);
}

static void
impl_surf_set_cookie_policy(SurfRuntime *rt, uint64_t cid, uint32_t policy)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    WebKitCookieAcceptPolicy wp = WEBKIT_COOKIE_POLICY_ACCEPT_ALWAYS;
    if (!slot || !slot->context)
        return;
    if (policy == SURF_COOKIE_ACCEPT_NEVER)
        wp = WEBKIT_COOKIE_POLICY_ACCEPT_NEVER;
    else if (policy == SURF_COOKIE_ACCEPT_NO_THIRD_PARTY)
        wp = WEBKIT_COOKIE_POLICY_ACCEPT_NO_THIRD_PARTY;
    webkit_cookie_manager_set_accept_policy(
        webkit_web_context_get_cookie_manager(slot->context), wp);
}

static void
impl_surf_set_tls_strict(SurfRuntime *rt, uint64_t cid, uint32_t strict)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (!slot || !slot->view)
        return;
    webkit_website_data_manager_set_tls_errors_policy(
        webkit_web_view_get_website_data_manager(slot->view),
        strict ? WEBKIT_TLS_ERRORS_POLICY_FAIL : WEBKIT_TLS_ERRORS_POLICY_IGNORE);
}

static void
impl_surf_set_cache_model(SurfRuntime *rt, uint64_t cid, uint32_t disk_cache)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (!slot || !slot->context)
        return;
    webkit_web_context_set_cache_model(
        slot->context,
        disk_cache ? WEBKIT_CACHE_MODEL_WEB_BROWSER : WEBKIT_CACHE_MODEL_DOCUMENT_VIEWER);
}

static uint32_t
impl_surf_allow_tls_cert_file(SurfRuntime *rt, uint64_t cid,
                         const char *cert_path, const char *host)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    GTlsCertificate *cert;
    if (!slot || !slot->context || !cert_path || !cert_path[0] || !host || !host[0])
        return 0;
    cert = g_tls_certificate_new_from_file(cert_path, NULL);
    if (!cert)
        return 0;
    webkit_web_context_allow_tls_certificate_for_host(slot->context, cert, host);
    g_object_unref(cert);
    return 1;
}

static uint32_t
impl_surf_get_tls_info(SurfRuntime *rt, uint64_t cid, uint32_t *out_err_flags)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    GTlsCertificate *cert = NULL;
    GTlsCertificateFlags err = 0;
    gboolean ok;

    if (out_err_flags)
        *out_err_flags = 0;
    if (!slot || !slot->view)
        return 0;

    ok = webkit_web_view_get_tls_info(slot->view, &cert, &err);
    g_clear_object(&slot->cert);
    if (ok && cert)
        slot->cert = g_object_ref(cert);
    if (out_err_flags)
        *out_err_flags = (uint32_t)err;
    return ok ? 1u : 0u;
}

static void
impl_surf_clear_failed_cert(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot)
        g_clear_object(&slot->failedcert);
}

static void
impl_surf_show_cert_dialog(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    GTlsCertificate *cert;
    GByteArray *crt = NULL;
    GcrCertificate *gcrt;
    GtkWidget *win;
    GcrCertificateWidget *wcert;

    if (!slot)
        return;
    cert = slot->failedcert ? slot->failedcert : slot->cert;
    if (!cert)
        return;

    g_object_get(cert, "certificate", &crt, NULL);
    if (!crt)
        return;
    gcrt = gcr_simple_certificate_new(crt->data, crt->len);
    g_byte_array_unref(crt);

    win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    wcert = gcr_certificate_widget_new(gcrt);
    g_object_unref(gcrt);

    gtk_container_add(GTK_CONTAINER(win), GTK_WIDGET(wcert));
    gtk_widget_show_all(win);
}

static void
impl_surf_clipboard_set(SurfRuntime *rt, const char *text, uint32_t primary_selection)
{
    GdkAtom sel = primary_selection ? GDK_SELECTION_PRIMARY : GDK_SELECTION_CLIPBOARD;
    (void)rt;
    gtk_clipboard_set_text(gtk_clipboard_get(sel), text ? text : "", -1);
}

static void
impl_surf_clipboard_request(SurfRuntime *rt, uint64_t cid, uint32_t primary_selection)
{
    GdkAtom sel = primary_selection ? GDK_SELECTION_PRIMARY : GDK_SELECTION_CLIPBOARD;
    ClipboardCbData *req;
    if (!rt)
        return;
    req = g_new0(ClipboardCbData, 1);
    req->rt = rt;
    req->cid = cid;
    gtk_clipboard_request_text(gtk_clipboard_get(sel), on_clipboard_text, req);
}

/* Async policy and permission responses */

static void
impl_surf_policy_respond(SurfRuntime *rt, uint64_t decision_id, uint32_t use_decision)
{
    guint i;
    if (!rt || decision_id == 0)
        return;
    for (i = 0; i < rt->policies->len; ++i) {
        PendingPolicy *p = &g_array_index(rt->policies, PendingPolicy, i);
        if (p->id == decision_id) {
            WebKitPolicyDecision *d = p->decision;
            g_array_remove_index_fast(rt->policies, i);
            if (d) {
                if (use_decision)
                    webkit_policy_decision_use(d);
                else
                    webkit_policy_decision_ignore(d);
                g_object_unref(d);
            }
            return;
        }
    }
}

static void
impl_surf_permission_respond(SurfRuntime *rt, uint64_t perm_id, uint32_t allow)
{
    guint i;
    if (!rt || perm_id == 0)
        return;
    for (i = 0; i < rt->perms->len; ++i) {
        PendingPerm *p = &g_array_index(rt->perms, PendingPerm, i);
        if (p->id == perm_id) {
            WebKitPermissionRequest *r = p->request;
            g_array_remove_index_fast(rt->perms, i);
            if (r) {
                if (allow)
                    webkit_permission_request_allow(r);
                else
                    webkit_permission_request_deny(r);
                g_object_unref(r);
            }
            return;
        }
    }
}

/* Overlay UI, omnibar, and styling */

static void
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

static void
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

static void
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

static void
impl_surf_ui_omnibar_open(SurfRuntime *rt, uint64_t cid, const char *initial_text,
                          const char *badge_text, const char *hint_text, uint32_t mode)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (!slot || !slot->omni_backdrop || !slot->omni_entry)
        return;

    slot->omni_mode = mode;
    slot->omni_open = 1u;

    if (slot->omni_badge) {
        gtk_label_set_text(GTK_LABEL(slot->omni_badge), badge_text ? badge_text : "");
        if (badge_text && badge_text[0])
            gtk_widget_show(slot->omni_badge);
        else
            gtk_widget_hide(slot->omni_badge);
    }
    if (slot->omni_hint)
        gtk_label_set_text(GTK_LABEL(slot->omni_hint), hint_text ? hint_text : "");

    gtk_entry_set_placeholder_text(
        GTK_ENTRY(slot->omni_entry),
        mode == 1u ? "Find in page..."
                   : "Enter URL, ?bang query, or search history & bookmarks...");

    slot->omni_suppress_change = 1u;
    gtk_entry_set_text(GTK_ENTRY(slot->omni_entry), initial_text ? initial_text : "");
    slot->omni_suppress_change = 0u;

    gtk_widget_show(slot->omni_backdrop);
    gtk_widget_grab_focus(slot->omni_entry);
    gtk_editable_select_region(GTK_EDITABLE(slot->omni_entry), 0, -1);
}

static void
impl_surf_ui_omnibar_close(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    omnibar_close_local(slot);
}

static void
impl_surf_ui_omnibar_clear_items(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    GList *children;
    GList *iter;
    if (!slot || !slot->omni_list)
        return;

    children = gtk_container_get_children(GTK_CONTAINER(slot->omni_list));
    for (iter = children; iter != NULL; iter = iter->next)
        gtk_widget_destroy(GTK_WIDGET(iter->data));
    g_list_free(children);

    if (slot->omni_scroll)
        gtk_widget_hide(slot->omni_scroll);
}

static void
impl_surf_ui_omnibar_add_item(SurfRuntime *rt, uint64_t cid, const char *tag,
                              const char *title, const char *subtitle)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    gboolean is_first;
    GtkWidget *row;
    GtkWidget *hbox;
    GtkWidget *vbox;
    GtkWidget *title_lbl;

    if (!slot || !slot->omni_list)
        return;

    is_first = (gtk_list_box_get_row_at_index(GTK_LIST_BOX(slot->omni_list), 0) == NULL);

    row = gtk_list_box_row_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(row), "surf-omnibar-row");

    hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_container_add(GTK_CONTAINER(row), hbox);

    if (tag && tag[0]) {
        GtkWidget *tag_lbl = gtk_label_new(tag);
        gtk_style_context_add_class(gtk_widget_get_style_context(tag_lbl), "surf-row-tag");
        gtk_widget_set_valign(tag_lbl, GTK_ALIGN_CENTER);
        gtk_label_set_width_chars(GTK_LABEL(tag_lbl), 5);
        gtk_box_pack_start(GTK_BOX(hbox), tag_lbl, FALSE, FALSE, 0);
    }

    vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_hexpand(vbox, TRUE);

    title_lbl = gtk_label_new(title ? title : "");
    gtk_style_context_add_class(gtk_widget_get_style_context(title_lbl), "surf-row-title");
    gtk_label_set_xalign(GTK_LABEL(title_lbl), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(title_lbl), PANGO_ELLIPSIZE_END);
    gtk_label_set_single_line_mode(GTK_LABEL(title_lbl), TRUE);
    gtk_box_pack_start(GTK_BOX(vbox), title_lbl, FALSE, FALSE, 0);

    if (subtitle && subtitle[0]) {
        GtkWidget *sub_lbl = gtk_label_new(subtitle);
        gtk_style_context_add_class(gtk_widget_get_style_context(sub_lbl), "surf-row-sub");
        gtk_label_set_xalign(GTK_LABEL(sub_lbl), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(sub_lbl), PANGO_ELLIPSIZE_END);
        gtk_label_set_single_line_mode(GTK_LABEL(sub_lbl), TRUE);
        gtk_box_pack_start(GTK_BOX(vbox), sub_lbl, FALSE, FALSE, 0);
    }

    gtk_box_pack_start(GTK_BOX(hbox), vbox, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(slot->omni_list), row);
    gtk_widget_show_all(row);
    if (slot->omni_scroll)
        gtk_widget_show(slot->omni_scroll);
    if (is_first)
        gtk_list_box_select_row(GTK_LIST_BOX(slot->omni_list), GTK_LIST_BOX_ROW(row));
}

static uint32_t
impl_surf_ui_omnibar_is_open(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    return (slot && slot->omni_open) ? 1u : 0u;
}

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
