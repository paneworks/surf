#include "surf_webkit_loader.h"

/* Settings, TLS, clipboard, policy, permission, and UI C ABI wrappers */

void
surf_set_bool_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id,
                      uint32_t val)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_set_bool_setting(rt, cid, setting_id, val);
}

void
surf_set_int_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id,
                     int32_t val)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_set_int_setting(rt, cid, setting_id, val);
}

void
surf_set_str_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id,
                     const char *val)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_set_str_setting(rt, cid, setting_id, val);
}

void
surf_set_str_list_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id,
                          const char *joined_csv)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_set_str_list_setting(rt, cid, setting_id, joined_csv);
}

const char *
surf_set_user_agent(SurfRuntime *rt, uint64_t cid, const char *full_ua,
                    uint32_t append_surf_ua, const char *version)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    return vt ? vt->surf_set_user_agent(rt, cid, full_ua, append_surf_ua, version) : "";
}

void
surf_set_dark_mode(SurfRuntime *rt, uint32_t enabled)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_set_dark_mode(rt, enabled);
}

void
surf_set_cookie_policy(SurfRuntime *rt, uint64_t cid, uint32_t policy)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_set_cookie_policy(rt, cid, policy);
}

void
surf_set_tls_strict(SurfRuntime *rt, uint64_t cid, uint32_t strict)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_set_tls_strict(rt, cid, strict);
}

void
surf_set_cache_model(SurfRuntime *rt, uint64_t cid, uint32_t disk_cache)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_set_cache_model(rt, cid, disk_cache);
}

uint32_t
surf_allow_tls_cert_file(SurfRuntime *rt, uint64_t cid,
                         const char *cert_path, const char *host)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    return vt ? vt->surf_allow_tls_cert_file(rt, cid, cert_path, host) : 0;
}

uint32_t
surf_get_tls_info(SurfRuntime *rt, uint64_t cid, uint32_t *out_err_flags)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (!vt) {
        if (out_err_flags)
            *out_err_flags = 0;
        return 0;
    }
    return vt->surf_get_tls_info(rt, cid, out_err_flags);
}

void
surf_clear_failed_cert(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_clear_failed_cert(rt, cid);
}

void
surf_show_cert_dialog(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_show_cert_dialog(rt, cid);
}

void
surf_clipboard_set(SurfRuntime *rt, const char *text, uint32_t primary_selection)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_clipboard_set(rt, text, primary_selection);
}

void
surf_clipboard_request(SurfRuntime *rt, uint64_t cid, uint32_t primary_selection)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_clipboard_request(rt, cid, primary_selection);
}

void
surf_policy_respond(SurfRuntime *rt, uint64_t decision_id, uint32_t use_decision)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_policy_respond(rt, decision_id, use_decision);
}

void
surf_permission_respond(SurfRuntime *rt, uint64_t perm_id, uint32_t allow)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_permission_respond(rt, perm_id, allow);
}

void
surf_ui_apply_css(SurfRuntime *rt, const char *css)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_ui_apply_css(rt, css);
}

void
surf_ui_set_progress(SurfRuntime *rt, uint64_t cid, int32_t pct)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_ui_set_progress(rt, cid, pct);
}

void
surf_ui_set_status(SurfRuntime *rt, uint64_t cid, const char *text, uint32_t visible)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_ui_set_status(rt, cid, text, visible);
}

void
surf_ui_omnibar_open(SurfRuntime *rt, uint64_t cid, const char *initial_text,
                     const char *badge_text, const char *hint_text, uint32_t mode)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_ui_omnibar_open(rt, cid, initial_text, badge_text, hint_text, mode);
}

void
surf_ui_omnibar_close(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_ui_omnibar_close(rt, cid);
}

void
surf_ui_omnibar_clear_items(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_ui_omnibar_clear_items(rt, cid);
}

void
surf_ui_omnibar_add_item(SurfRuntime *rt, uint64_t cid, const char *tag,
                         const char *title, const char *subtitle)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_ui_omnibar_add_item(rt, cid, tag, title, subtitle);
}

uint32_t
surf_ui_omnibar_is_open(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    return vt ? vt->surf_ui_omnibar_is_open(rt, cid) : 0;
}
