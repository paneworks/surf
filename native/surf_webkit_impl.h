#ifndef SURF_WEBKIT_IMPL_H
#define SURF_WEBKIT_IMPL_H

#include "surf_webkit.h"

typedef struct SurfBridgeVtable {
    SurfRuntime *(*surf_rt_new)(const char *backend_hint);
    void         (*surf_rt_free)(SurfRuntime *rt);
    uint32_t     (*surf_rt_backend_kind)(SurfRuntime *rt);
    uint64_t     (*surf_rt_poll_step)(SurfRuntime *rt, const int32_t *extra_fds,
                                      uint32_t n_extra_fds, int32_t timeout_ms);
    uint32_t     (*surf_rt_next_event)(SurfRuntime *rt, SurfEvent *out_ev);
    const char  *(*surf_rt_event_str0)(SurfRuntime *rt);
    const char  *(*surf_rt_event_str1)(SurfRuntime *rt);

    void (*surf_rt_set_kiosk)(SurfRuntime *rt, uint32_t enabled);
    void (*surf_rt_clear_binds)(SurfRuntime *rt);
    void (*surf_rt_add_key_bind)(SurfRuntime *rt, uint32_t bind_id,
                                 uint32_t mod_mask, uint32_t keyval);
    void (*surf_rt_add_btn_bind)(SurfRuntime *rt, uint32_t bind_id,
                                 uint32_t target_mask, uint32_t mod_mask,
                                 uint32_t button, uint32_t stop_event);

    uint64_t (*surf_client_create)(SurfRuntime *rt, uint32_t ephemeral,
                                   const char *cache_dir, const char *cookie_file);
    void     (*surf_client_show_window)(SurfRuntime *rt, uint64_t cid,
                                        const char *wm_class, const char *role,
                                        int32_t width, int32_t height, uint32_t hide_bg);
    void     (*surf_client_destroy_window)(SurfRuntime *rt, uint64_t cid);
    void     (*surf_client_stop_and_drop)(SurfRuntime *rt, uint64_t cid);
    uint64_t (*surf_client_page_id)(SurfRuntime *rt, uint64_t cid);
    void     (*surf_client_set_title)(SurfRuntime *rt, uint64_t cid, const char *title);
    void     (*surf_client_set_fullscreen)(SurfRuntime *rt, uint64_t cid, uint32_t enabled);
    void     (*surf_client_sync_display)(SurfRuntime *rt, uint64_t cid);

    void        (*surf_view_load_uri)(SurfRuntime *rt, uint64_t cid, const char *uri);
    void        (*surf_view_load_alternate_html)(SurfRuntime *rt, uint64_t cid,
                                                 const char *html, const char *content_uri);
    const char *(*surf_view_get_uri)(SurfRuntime *rt, uint64_t cid);
    void        (*surf_view_reload)(SurfRuntime *rt, uint64_t cid, uint32_t bypass_cache);
    void        (*surf_view_stop_loading)(SurfRuntime *rt, uint64_t cid);
    void        (*surf_view_go_back)(SurfRuntime *rt, uint64_t cid);
    void        (*surf_view_go_forward)(SurfRuntime *rt, uint64_t cid);
    void        (*surf_view_set_zoom)(SurfRuntime *rt, uint64_t cid, double level);
    double      (*surf_view_get_zoom)(SurfRuntime *rt, uint64_t cid);
    void        (*surf_view_eval_js)(SurfRuntime *rt, uint64_t cid, const char *script,
                                     uint32_t isolated_world);
    void        (*surf_view_clear_styles)(SurfRuntime *rt, uint64_t cid);
    void        (*surf_view_add_style)(SurfRuntime *rt, uint64_t cid, const char *css);
    void        (*surf_view_find_search)(SurfRuntime *rt, uint64_t cid, const char *text,
                                         uint32_t opts);
    void        (*surf_view_find_next)(SurfRuntime *rt, uint64_t cid);
    void        (*surf_view_find_prev)(SurfRuntime *rt, uint64_t cid);
    void        (*surf_view_find_finish)(SurfRuntime *rt, uint64_t cid);
    const char *(*surf_view_find_text)(SurfRuntime *rt, uint64_t cid);
    void        (*surf_view_print)(SurfRuntime *rt, uint64_t cid);
    void        (*surf_view_toggle_inspector)(SurfRuntime *rt, uint64_t cid, uint32_t allowed);

    void        (*surf_set_bool_setting)(SurfRuntime *rt, uint64_t cid,
                                         uint32_t setting_id, uint32_t val);
    void        (*surf_set_int_setting)(SurfRuntime *rt, uint64_t cid,
                                        uint32_t setting_id, int32_t val);
    void        (*surf_set_str_setting)(SurfRuntime *rt, uint64_t cid,
                                        uint32_t setting_id, const char *val);
    void        (*surf_set_str_list_setting)(SurfRuntime *rt, uint64_t cid,
                                             uint32_t setting_id, const char *joined_csv);
    const char *(*surf_set_user_agent)(SurfRuntime *rt, uint64_t cid, const char *full_ua,
                                       uint32_t append_surf_ua, const char *version);
    void        (*surf_set_dark_mode)(SurfRuntime *rt, uint32_t enabled);
    void        (*surf_set_cookie_policy)(SurfRuntime *rt, uint64_t cid, uint32_t policy);
    void        (*surf_set_tls_strict)(SurfRuntime *rt, uint64_t cid, uint32_t strict);
    void        (*surf_set_cache_model)(SurfRuntime *rt, uint64_t cid, uint32_t disk_cache);
    uint32_t    (*surf_allow_tls_cert_file)(SurfRuntime *rt, uint64_t cid,
                                            const char *cert_path, const char *host);
    uint32_t    (*surf_get_tls_info)(SurfRuntime *rt, uint64_t cid, uint32_t *out_err_flags);
    void        (*surf_clear_failed_cert)(SurfRuntime *rt, uint64_t cid);
    void        (*surf_show_cert_dialog)(SurfRuntime *rt, uint64_t cid);
    void        (*surf_clipboard_set)(SurfRuntime *rt, const char *text,
                                      uint32_t primary_selection);
    void        (*surf_clipboard_request)(SurfRuntime *rt, uint64_t cid,
                                          uint32_t primary_selection);

    void (*surf_policy_respond)(SurfRuntime *rt, uint64_t decision_id, uint32_t use_decision);
    void (*surf_permission_respond)(SurfRuntime *rt, uint64_t perm_id, uint32_t allow);

    void     (*surf_ui_apply_css)(SurfRuntime *rt, const char *css);
    void     (*surf_ui_set_progress)(SurfRuntime *rt, uint64_t cid, int32_t pct);
    void     (*surf_ui_set_status)(SurfRuntime *rt, uint64_t cid, const char *text,
                                   uint32_t visible);
    void     (*surf_ui_omnibar_open)(SurfRuntime *rt, uint64_t cid, const char *initial_text,
                                     const char *badge_text, const char *hint_text,
                                     uint32_t mode);
    void     (*surf_ui_omnibar_close)(SurfRuntime *rt, uint64_t cid);
    void     (*surf_ui_omnibar_clear_items)(SurfRuntime *rt, uint64_t cid);
    void     (*surf_ui_omnibar_add_item)(SurfRuntime *rt, uint64_t cid, const char *tag,
                                         const char *title, const char *subtitle);
    uint32_t (*surf_ui_omnibar_is_open)(SurfRuntime *rt, uint64_t cid);
} SurfBridgeVtable;

const SurfBridgeVtable *surf_impl_vtable(void);

#endif
