#ifndef ENGINE_VTABLE_H
#define ENGINE_VTABLE_H

#include "engine.h"

#define ENGINE_ABI_VERSION 1u

typedef struct EngineVtable {
    uint32_t       abi_version;
    EngineRuntime *(*engine_rt_new)(void);
    void           (*engine_rt_free)(EngineRuntime *rt);
    const char    *(*engine_rt_name)(EngineRuntime *rt);
    uint64_t       (*engine_rt_poll_step)(EngineRuntime *rt, const int32_t *extra_fds,
                                          size_t n_fds, int32_t timeout_ms);
    uint32_t       (*engine_rt_next_event)(EngineRuntime *rt, EngineEvent *out_ev);
    const char    *(*engine_rt_event_str0)(EngineRuntime *rt);
    const char    *(*engine_rt_event_str1)(EngineRuntime *rt);

    uint64_t (*engine_view_create)(EngineRuntime *rt, uint32_t ephemeral,
                                   const char *cache_dir, const char *cookie_file,
                                   int32_t width, int32_t height, double scale);
    void     (*engine_view_resize)(EngineRuntime *rt, uint64_t vid,
                                   int32_t width, int32_t height, double scale);
    void     (*engine_view_set_focus)(EngineRuntime *rt, uint64_t vid, uint32_t focused);
    void     (*engine_view_destroy)(EngineRuntime *rt, uint64_t vid);
    uint64_t (*engine_view_page_id)(EngineRuntime *rt, uint64_t vid);

    void (*engine_input_key)(EngineRuntime *rt, uint64_t vid, uint32_t pressed,
                             uint32_t time_ms, uint32_t mods,
                             uint32_t keycode, uint32_t keyval);
    void (*engine_input_pointer_move)(EngineRuntime *rt, uint64_t vid,
                                      uint32_t time_ms, uint32_t mods,
                                      double x, double y);
    void (*engine_input_pointer_button)(EngineRuntime *rt, uint64_t vid,
                                        uint32_t pressed, uint32_t time_ms,
                                        uint32_t mods, uint32_t button,
                                        double x, double y);
    void (*engine_input_pointer_leave)(EngineRuntime *rt, uint64_t vid,
                                       uint32_t time_ms, double x, double y);
    void (*engine_input_scroll)(EngineRuntime *rt, uint64_t vid, uint32_t time_ms,
                                uint32_t mods, double dx, double dy,
                                uint32_t precise, double x, double y);

    uint32_t (*engine_frame_acquire)(EngineRuntime *rt, uint64_t vid,
                                     EngineFrame *out_frame);
    uint32_t (*engine_frame_copy_shm)(EngineRuntime *rt, uint64_t vid,
                                      uint8_t *dst, size_t dst_len);
    void     (*engine_frame_release)(EngineRuntime *rt, uint64_t vid, uint64_t frame_id);

    void        (*engine_view_load_uri)(EngineRuntime *rt, uint64_t vid, const char *uri);
    void        (*engine_view_load_alternate_html)(EngineRuntime *rt, uint64_t vid,
                                                   const char *html,
                                                   const char *content_uri);
    const char *(*engine_view_get_uri)(EngineRuntime *rt, uint64_t vid);
    void        (*engine_view_reload)(EngineRuntime *rt, uint64_t vid,
                                      uint32_t bypass_cache);
    void        (*engine_view_stop_loading)(EngineRuntime *rt, uint64_t vid);
    void        (*engine_view_go_back)(EngineRuntime *rt, uint64_t vid);
    void        (*engine_view_go_forward)(EngineRuntime *rt, uint64_t vid);
    void        (*engine_view_set_zoom)(EngineRuntime *rt, uint64_t vid, double level);
    double      (*engine_view_get_zoom)(EngineRuntime *rt, uint64_t vid);
    void        (*engine_view_eval_js)(EngineRuntime *rt, uint64_t vid,
                                       const char *script, uint32_t isolated_world);
    void        (*engine_view_set_background_color)(EngineRuntime *rt, uint64_t vid,
                                                    uint32_t rgba);
    void        (*engine_view_clear_scripts)(EngineRuntime *rt, uint64_t vid);
    void        (*engine_view_add_user_script)(EngineRuntime *rt, uint64_t vid,
                                               const char *script, uint32_t at_start,
                                               uint32_t all_frames,
                                               uint32_t isolated_world);
    void        (*engine_view_clear_styles)(EngineRuntime *rt, uint64_t vid);
    void        (*engine_view_add_style)(EngineRuntime *rt, uint64_t vid, const char *css);
    void        (*engine_view_find_search)(EngineRuntime *rt, uint64_t vid,
                                           const char *text, uint32_t opts);
    void        (*engine_view_find_next)(EngineRuntime *rt, uint64_t vid);
    void        (*engine_view_find_prev)(EngineRuntime *rt, uint64_t vid);
    void        (*engine_view_find_finish)(EngineRuntime *rt, uint64_t vid);
    const char *(*engine_view_find_text)(EngineRuntime *rt, uint64_t vid);
    void        (*engine_view_toggle_inspector)(EngineRuntime *rt, uint64_t vid,
                                                uint32_t allowed);

    void        (*engine_set_bool_setting)(EngineRuntime *rt, uint64_t vid,
                                           uint32_t setting_id, uint32_t val);
    void        (*engine_set_int_setting)(EngineRuntime *rt, uint64_t vid,
                                          uint32_t setting_id, int32_t val);
    void        (*engine_set_str_setting)(EngineRuntime *rt, uint64_t vid,
                                          uint32_t setting_id, const char *val);
    void        (*engine_set_str_list_setting)(EngineRuntime *rt, uint64_t vid,
                                               uint32_t setting_id,
                                               const char *joined_csv);
    const char *(*engine_set_user_agent)(EngineRuntime *rt, uint64_t vid,
                                         const char *full_ua, uint32_t append_surf_ua,
                                         const char *version);
    void        (*engine_set_dark_mode)(EngineRuntime *rt, uint32_t enabled);
    void        (*engine_set_cookie_policy)(EngineRuntime *rt, uint64_t vid,
                                            uint32_t policy);
    void        (*engine_set_tls_strict)(EngineRuntime *rt, uint64_t vid, uint32_t strict);
    void        (*engine_set_cache_model)(EngineRuntime *rt, uint64_t vid,
                                          uint32_t disk_cache);
    void        (*engine_set_proxy)(EngineRuntime *rt, uint64_t vid, uint32_t mode,
                                    const char *default_uri, const char *ignore_csv,
                                    const char *scheme_csv);
    void        (*engine_set_itp)(EngineRuntime *rt, uint64_t vid, uint32_t enabled);
    uint32_t    (*engine_allow_tls_cert_file)(EngineRuntime *rt, uint64_t vid,
                                              const char *cert_path, const char *host);
    uint32_t    (*engine_get_tls_info)(EngineRuntime *rt, uint64_t vid, uint32_t *out_err);
    const char *(*engine_get_tls_pem)(EngineRuntime *rt, uint64_t vid);
    void        (*engine_clear_failed_cert)(EngineRuntime *rt, uint64_t vid);
    void        (*engine_policy_respond)(EngineRuntime *rt, uint64_t decision_id,
                                         uint32_t use_decision);
    void        (*engine_permission_respond)(EngineRuntime *rt, uint64_t perm_id,
                                             uint32_t allow);
    void        (*engine_view_set_content_filter)(EngineRuntime *rt, uint64_t vid,
                                                  const char *store_dir,
                                                  const char *filter_id,
                                                  const char *rules_json);
    void        (*engine_view_clear_content_filters)(EngineRuntime *rt, uint64_t vid);
} EngineVtable;

const EngineVtable *engine_impl_vtable(void);

#endif
