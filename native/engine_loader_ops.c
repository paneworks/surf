#include "engine_loader.h"

/* View navigation, scripts, styles, find, and inspector wrappers */

void
engine_view_load_uri(EngineRuntime *rt, uint64_t vid, const char *uri)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_load_uri)
        vt->engine_view_load_uri(rt, vid, uri);
}

void
engine_view_load_alternate_html(EngineRuntime *rt, uint64_t vid,
                                const char *html, const char *content_uri)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_load_alternate_html)
        vt->engine_view_load_alternate_html(rt, vid, html, content_uri);
}

const char *
engine_view_get_uri(EngineRuntime *rt, uint64_t vid)
{
    const EngineVtable *vt = engine_active_vtable();
    return (vt && vt->engine_view_get_uri) ? vt->engine_view_get_uri(rt, vid) : "";
}

void
engine_view_reload(EngineRuntime *rt, uint64_t vid, uint32_t bypass_cache)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_reload)
        vt->engine_view_reload(rt, vid, bypass_cache);
}

void
engine_view_stop_loading(EngineRuntime *rt, uint64_t vid)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_stop_loading)
        vt->engine_view_stop_loading(rt, vid);
}

void
engine_view_go_back(EngineRuntime *rt, uint64_t vid)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_go_back)
        vt->engine_view_go_back(rt, vid);
}

void
engine_view_go_forward(EngineRuntime *rt, uint64_t vid)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_go_forward)
        vt->engine_view_go_forward(rt, vid);
}

void
engine_view_set_zoom(EngineRuntime *rt, uint64_t vid, double level)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_set_zoom)
        vt->engine_view_set_zoom(rt, vid, level);
}

double
engine_view_get_zoom(EngineRuntime *rt, uint64_t vid)
{
    const EngineVtable *vt = engine_active_vtable();
    return (vt && vt->engine_view_get_zoom) ? vt->engine_view_get_zoom(rt, vid) : 1.0;
}

void
engine_view_eval_js(EngineRuntime *rt, uint64_t vid,
                    const char *script, uint32_t isolated_world)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_eval_js)
        vt->engine_view_eval_js(rt, vid, script, isolated_world);
}

void
engine_view_set_background_color(EngineRuntime *rt, uint64_t vid, uint32_t rgba)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_set_background_color)
        vt->engine_view_set_background_color(rt, vid, rgba);
}

void
engine_view_clear_scripts(EngineRuntime *rt, uint64_t vid)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_clear_scripts)
        vt->engine_view_clear_scripts(rt, vid);
}

void
engine_view_add_user_script(EngineRuntime *rt, uint64_t vid,
                            const char *script, uint32_t at_start,
                            uint32_t all_frames, uint32_t isolated_world)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_add_user_script) {
        vt->engine_view_add_user_script(rt, vid, script, at_start,
                                        all_frames, isolated_world);
    }
}

void
engine_view_clear_styles(EngineRuntime *rt, uint64_t vid)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_clear_styles)
        vt->engine_view_clear_styles(rt, vid);
}

void
engine_view_add_style(EngineRuntime *rt, uint64_t vid, const char *css)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_add_style)
        vt->engine_view_add_style(rt, vid, css);
}

void
engine_view_set_content_filter(EngineRuntime *rt, uint64_t vid,
                               const char *store_dir,
                               const char *filter_id,
                               const char *rules_json)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_set_content_filter) {
        vt->engine_view_set_content_filter(rt, vid, store_dir,
                                           filter_id, rules_json);
    }
}

void
engine_view_clear_content_filters(EngineRuntime *rt, uint64_t vid)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_clear_content_filters)
        vt->engine_view_clear_content_filters(rt, vid);
}

void
engine_view_find_search(EngineRuntime *rt, uint64_t vid,
                        const char *text, uint32_t opts)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_find_search)
        vt->engine_view_find_search(rt, vid, text, opts);
}

void
engine_view_find_next(EngineRuntime *rt, uint64_t vid)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_find_next)
        vt->engine_view_find_next(rt, vid);
}

void
engine_view_find_prev(EngineRuntime *rt, uint64_t vid)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_find_prev)
        vt->engine_view_find_prev(rt, vid);
}

void
engine_view_find_finish(EngineRuntime *rt, uint64_t vid)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_find_finish)
        vt->engine_view_find_finish(rt, vid);
}

const char *
engine_view_find_text(EngineRuntime *rt, uint64_t vid)
{
    const EngineVtable *vt = engine_active_vtable();
    return (vt && vt->engine_view_find_text) ? vt->engine_view_find_text(rt, vid) : "";
}

void
engine_view_toggle_inspector(EngineRuntime *rt, uint64_t vid, uint32_t allowed)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_view_toggle_inspector)
        vt->engine_view_toggle_inspector(rt, vid, allowed);
}

/* Settings, TLS, and policy/permission wrappers */

void
engine_set_bool_setting(EngineRuntime *rt, uint64_t vid,
                        uint32_t setting_id, uint32_t val)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_set_bool_setting)
        vt->engine_set_bool_setting(rt, vid, setting_id, val);
}

void
engine_set_int_setting(EngineRuntime *rt, uint64_t vid,
                       uint32_t setting_id, int32_t val)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_set_int_setting)
        vt->engine_set_int_setting(rt, vid, setting_id, val);
}

void
engine_set_str_setting(EngineRuntime *rt, uint64_t vid,
                       uint32_t setting_id, const char *val)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_set_str_setting)
        vt->engine_set_str_setting(rt, vid, setting_id, val);
}

void
engine_set_str_list_setting(EngineRuntime *rt, uint64_t vid,
                            uint32_t setting_id, const char *joined_csv)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_set_str_list_setting)
        vt->engine_set_str_list_setting(rt, vid, setting_id, joined_csv);
}

const char *
engine_set_user_agent(EngineRuntime *rt, uint64_t vid, const char *full_ua,
                      uint32_t append_surf_ua, const char *version)
{
    const EngineVtable *vt = engine_active_vtable();
    if (!vt || !vt->engine_set_user_agent)
        return "";
    return vt->engine_set_user_agent(rt, vid, full_ua, append_surf_ua, version);
}

void
engine_set_dark_mode(EngineRuntime *rt, uint32_t enabled)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_set_dark_mode)
        vt->engine_set_dark_mode(rt, enabled);
}

void
engine_set_cookie_policy(EngineRuntime *rt, uint64_t vid, uint32_t policy)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_set_cookie_policy)
        vt->engine_set_cookie_policy(rt, vid, policy);
}

void
engine_set_tls_strict(EngineRuntime *rt, uint64_t vid, uint32_t strict)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_set_tls_strict)
        vt->engine_set_tls_strict(rt, vid, strict);
}

void
engine_set_cache_model(EngineRuntime *rt, uint64_t vid, uint32_t disk_cache)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_set_cache_model)
        vt->engine_set_cache_model(rt, vid, disk_cache);
}

void
engine_set_proxy(EngineRuntime *rt, uint64_t vid, uint32_t mode,
                 const char *default_uri, const char *ignore_csv,
                 const char *scheme_csv)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_set_proxy)
        vt->engine_set_proxy(rt, vid, mode, default_uri, ignore_csv, scheme_csv);
}

void
engine_set_itp(EngineRuntime *rt, uint64_t vid, uint32_t enabled)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_set_itp)
        vt->engine_set_itp(rt, vid, enabled);
}

uint32_t
engine_allow_tls_cert_file(EngineRuntime *rt, uint64_t vid,
                           const char *cert_path, const char *host)
{
    const EngineVtable *vt = engine_active_vtable();
    if (!vt || !vt->engine_allow_tls_cert_file)
        return 0;
    return vt->engine_allow_tls_cert_file(rt, vid, cert_path, host);
}

uint32_t
engine_get_tls_info(EngineRuntime *rt, uint64_t vid, uint32_t *out_err)
{
    const EngineVtable *vt = engine_active_vtable();
    if (!vt || !vt->engine_get_tls_info) {
        if (out_err)
            *out_err = 0;
        return 0;
    }
    return vt->engine_get_tls_info(rt, vid, out_err);
}

const char *
engine_get_tls_pem(EngineRuntime *rt, uint64_t vid)
{
    const EngineVtable *vt = engine_active_vtable();
    return (vt && vt->engine_get_tls_pem) ? vt->engine_get_tls_pem(rt, vid) : "";
}

void
engine_clear_failed_cert(EngineRuntime *rt, uint64_t vid)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_clear_failed_cert)
        vt->engine_clear_failed_cert(rt, vid);
}

void
engine_policy_respond(EngineRuntime *rt, uint64_t decision_id, uint32_t use_decision)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_policy_respond)
        vt->engine_policy_respond(rt, decision_id, use_decision);
}

void
engine_permission_respond(EngineRuntime *rt, uint64_t perm_id, uint32_t allow)
{
    const EngineVtable *vt = engine_active_vtable();
    if (vt && vt->engine_permission_respond)
        vt->engine_permission_respond(rt, perm_id, allow);
}
