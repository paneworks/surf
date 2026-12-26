#include "surf_webkit_internal.h"

/* View navigation, scripts, styles, search, zoom, print, inspector */

void
impl_surf_view_load_uri(SurfRuntime *rt, uint64_t cid, const char *uri)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view && uri)
        webkit_web_view_load_uri(slot->view, uri);
}

void
impl_surf_view_load_alternate_html(SurfRuntime *rt, uint64_t cid,
                                   const char *html, const char *content_uri)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_web_view_load_alternate_html(slot->view, html ? html : "",
                                            content_uri ? content_uri : "", NULL);
}

const char *
impl_surf_view_get_uri(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    const char *uri;
    if (!slot || !slot->view)
        return "";
    uri = webkit_web_view_get_uri(slot->view);
    return uri ? uri : "";
}

void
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

void
impl_surf_view_stop_loading(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_web_view_stop_loading(slot->view);
}

void
impl_surf_view_go_back(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_web_view_go_back(slot->view);
}

void
impl_surf_view_go_forward(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_web_view_go_forward(slot->view);
}

void
impl_surf_view_set_zoom(SurfRuntime *rt, uint64_t cid, double level)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_web_view_set_zoom_level(slot->view, level);
}

double
impl_surf_view_get_zoom(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    return (slot && slot->view) ? webkit_web_view_get_zoom_level(slot->view) : 1.0;
}

void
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

void
impl_surf_view_clear_styles(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view) {
        webkit_user_content_manager_remove_all_style_sheets(
            webkit_web_view_get_user_content_manager(slot->view));
    }
}

void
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

void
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

void
impl_surf_view_find_next(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_find_controller_search_next(webkit_web_view_get_find_controller(slot->view));
}

void
impl_surf_view_find_prev(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_find_controller_search_previous(webkit_web_view_get_find_controller(slot->view));
}

void
impl_surf_view_find_finish(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot && slot->view)
        webkit_find_controller_search_finish(webkit_web_view_get_find_controller(slot->view));
}

const char *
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

void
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

void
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

/* Clipboard and async policy/permission responses */

void
impl_surf_clipboard_set(SurfRuntime *rt, const char *text, uint32_t primary_selection)
{
    GdkAtom sel = primary_selection ? GDK_SELECTION_PRIMARY : GDK_SELECTION_CLIPBOARD;
    (void)rt;
    gtk_clipboard_set_text(gtk_clipboard_get(sel), text ? text : "", -1);
}

void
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

void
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

void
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
