#ifndef ENGINE_H
#define ENGINE_H

#include <stddef.h>
#include <stdint.h>

typedef struct EngineRuntime EngineRuntime;

typedef enum EngineEventKind {
    ENGINE_EV_NONE                = 0,
    ENGINE_EV_VIEW_CREATED        = 1,
    ENGINE_EV_READY_TO_SHOW       = 2,
    ENGINE_EV_LOAD_CHANGED        = 3,
    ENGINE_EV_PROGRESS            = 4,
    ENGINE_EV_TITLE               = 5,
    ENGINE_EV_MOUSE_TARGET        = 6,
    ENGINE_EV_DECIDE_POLICY       = 7,
    ENGINE_EV_PERMISSION_REQ      = 8,
    ENGINE_EV_TLS_FAILED          = 9,
    ENGINE_EV_INSECURE_CONTENT    = 10,
    ENGINE_EV_DOWNLOAD            = 11,
    ENGINE_EV_WEB_PROC_TERMINATED = 12,
    ENGINE_EV_CLOSE_VIEW          = 13,
    ENGINE_EV_FRAME_READY         = 14,
    ENGINE_EV_CURSOR_CHANGED      = 15
} EngineEventKind;

typedef enum EngineFrameKind {
    ENGINE_FRAME_NONE   = 0,
    ENGINE_FRAME_DMABUF = 1,
    ENGINE_FRAME_SHM    = 2
} EngineFrameKind;

typedef enum EngineSettingId {
    ENGINE_SET_CARET_BROWSING         = 1,
    ENGINE_SET_DNS_PREFETCH           = 2,
    ENGINE_SET_FILE_URLS_CROSS_ACCESS = 3,
    ENGINE_SET_INSPECTOR              = 4,
    ENGINE_SET_JAVASCRIPT             = 5,
    ENGINE_SET_LOAD_IMAGES            = 6,
    ENGINE_SET_MEDIA_MANUAL_PLAY      = 7,
    ENGINE_SET_SITE_QUIRKS            = 8,
    ENGINE_SET_SMOOTH_SCROLLING       = 9,
    ENGINE_SET_SPELL_CHECKING         = 10,
    ENGINE_SET_WEBGL                  = 11,
    ENGINE_SET_DISK_CACHE_HTML5       = 12,
    ENGINE_SET_FONT_SIZE              = 13,
    ENGINE_SET_DEFAULT_CHARSET        = 14,
    ENGINE_SET_PREFERRED_LANGUAGES    = 15,
    ENGINE_SET_SPELL_LANGUAGES        = 16,
    ENGINE_SET_HIDE_BACKGROUND        = 17,
    ENGINE_SET_STRICT_JAVASCRIPT      = 18
} EngineSettingId;

typedef enum EngineLoadEvent {
    ENGINE_LOAD_STARTED    = 0,
    ENGINE_LOAD_REDIRECTED = 1,
    ENGINE_LOAD_COMMITTED  = 2,
    ENGINE_LOAD_FINISHED   = 3
} EngineLoadEvent;

typedef enum EnginePolicyType {
    ENGINE_POLICY_NAVIGATION = 0,
    ENGINE_POLICY_NEW_WINDOW = 1,
    ENGINE_POLICY_RESPONSE   = 2
} EnginePolicyType;

typedef enum EnginePolicyFlags {
    ENGINE_POLICY_HAS_FRAME_NAME = 1,
    ENGINE_POLICY_MIME_SUPPORTED = 2
} EnginePolicyFlags;

typedef enum EngineNavType {
    ENGINE_NAV_LINK_CLICKED     = 0,
    ENGINE_NAV_FORM_SUBMITTED   = 1,
    ENGINE_NAV_BACK_FORWARD     = 2,
    ENGINE_NAV_RELOAD           = 3,
    ENGINE_NAV_FORM_RESUBMITTED = 4,
    ENGINE_NAV_OTHER            = 5
} EngineNavType;

typedef enum EnginePermKind {
    ENGINE_PERM_UNKNOWN     = 0,
    ENGINE_PERM_GEOLOCATION = 1,
    ENGINE_PERM_AUDIO       = 2,
    ENGINE_PERM_VIDEO       = 3
} EnginePermKind;

typedef enum EngineHitContext {
    ENGINE_HIT_DOCUMENT  = 2,
    ENGINE_HIT_LINK      = 4,
    ENGINE_HIT_IMAGE     = 8,
    ENGINE_HIT_MEDIA     = 16,
    ENGINE_HIT_EDITABLE  = 32,
    ENGINE_HIT_SCROLLBAR = 64,
    ENGINE_HIT_SELECTION = 128,
    ENGINE_HIT_ANY       = 254
} EngineHitContext;

typedef enum EngineCookiePolicy {
    ENGINE_COOKIE_ACCEPT_ALWAYS         = 0,
    ENGINE_COOKIE_ACCEPT_NEVER          = 1,
    ENGINE_COOKIE_ACCEPT_NO_THIRD_PARTY = 2
} EngineCookiePolicy;

typedef enum EngineTermReason {
    ENGINE_TERM_CRASHED         = 0,
    ENGINE_TERM_EXCEEDED_MEMORY = 1,
    ENGINE_TERM_BY_API          = 2
} EngineTermReason;

typedef enum EngineFindOpts {
    ENGINE_FIND_NONE             = 0,
    ENGINE_FIND_CASE_INSENSITIVE = 1,
    ENGINE_FIND_WRAP_AROUND      = 16
} EngineFindOpts;

typedef struct EngineEvent {
    uint32_t kind;
    uint32_t code;
    uint32_t flags;
    int32_t  ival;
    uint64_t view_id;
    uint64_t aux_id;
} EngineEvent;

/* DMABUF fd stays owned by the engine buffer until engine_frame_release. */
typedef struct EngineFrame {
    uint32_t kind;
    uint32_t width;
    uint32_t height;
    uint32_t format;
    uint32_t stride;
    uint32_t offset;
    uint32_t n_planes;
    int32_t  fd;
    uint32_t mod_lo;
    uint32_t mod_hi;
    uint64_t frame_id;
    uint64_t buf_id;
} EngineFrame;

/* Runtime lifecycle and event polling */
EngineRuntime *engine_rt_new(const char *engine_name);
void           engine_rt_free(EngineRuntime *rt);
const char    *engine_rt_name(EngineRuntime *rt);
uint64_t       engine_rt_poll_step(EngineRuntime *rt, const int32_t *extra_fds,
                                   size_t n_fds, int32_t timeout_ms);
uint32_t       engine_rt_next_event(EngineRuntime *rt, EngineEvent *out_ev);
const char    *engine_rt_event_str0(EngineRuntime *rt);
const char    *engine_rt_event_str1(EngineRuntime *rt);

/* View lifecycle */
uint64_t engine_view_create(EngineRuntime *rt, uint32_t ephemeral,
                            const char *cache_dir, const char *cookie_file,
                            int32_t width, int32_t height, double scale);
void     engine_view_resize(EngineRuntime *rt, uint64_t vid,
                            int32_t width, int32_t height, double scale);
void     engine_view_set_focus(EngineRuntime *rt, uint64_t vid, uint32_t focused);
void     engine_view_destroy(EngineRuntime *rt, uint64_t vid);
uint64_t engine_view_page_id(EngineRuntime *rt, uint64_t vid);

/* Input injection */
void engine_input_key(EngineRuntime *rt, uint64_t vid, uint32_t pressed,
                      uint32_t time_ms, uint32_t mods,
                      uint32_t keycode, uint32_t keyval);
void engine_input_pointer_move(EngineRuntime *rt, uint64_t vid,
                               uint32_t time_ms, uint32_t mods,
                               double x, double y);
void engine_input_pointer_button(EngineRuntime *rt, uint64_t vid,
                                 uint32_t pressed, uint32_t time_ms,
                                 uint32_t mods, uint32_t button,
                                 double x, double y);
void engine_input_pointer_leave(EngineRuntime *rt, uint64_t vid,
                                uint32_t time_ms, double x, double y);
void engine_input_scroll(EngineRuntime *rt, uint64_t vid, uint32_t time_ms,
                         uint32_t mods, double dx, double dy,
                         uint32_t precise, double x, double y);

/* Frame handoff */
uint32_t engine_frame_acquire(EngineRuntime *rt, uint64_t vid,
                              EngineFrame *out_frame);
uint32_t engine_frame_copy_shm(EngineRuntime *rt, uint64_t vid,
                               uint8_t *dst, size_t dst_len);
void     engine_frame_release(EngineRuntime *rt, uint64_t vid, uint64_t frame_id);

/* View navigation, scripts, styles, find, and inspector */
void        engine_view_load_uri(EngineRuntime *rt, uint64_t vid, const char *uri);
void        engine_view_load_alternate_html(EngineRuntime *rt, uint64_t vid,
                                            const char *html,
                                            const char *content_uri);
const char *engine_view_get_uri(EngineRuntime *rt, uint64_t vid);
void        engine_view_reload(EngineRuntime *rt, uint64_t vid, uint32_t bypass_cache);
void        engine_view_stop_loading(EngineRuntime *rt, uint64_t vid);
void        engine_view_go_back(EngineRuntime *rt, uint64_t vid);
void        engine_view_go_forward(EngineRuntime *rt, uint64_t vid);
void        engine_view_set_zoom(EngineRuntime *rt, uint64_t vid, double level);
double      engine_view_get_zoom(EngineRuntime *rt, uint64_t vid);
void        engine_view_eval_js(EngineRuntime *rt, uint64_t vid,
                                const char *script, uint32_t isolated_world);
void        engine_view_set_background_color(EngineRuntime *rt, uint64_t vid,
                                             uint32_t rgba);
void        engine_view_clear_scripts(EngineRuntime *rt, uint64_t vid);
void        engine_view_add_user_script(EngineRuntime *rt, uint64_t vid,
                                        const char *script, uint32_t at_start,
                                        uint32_t all_frames,
                                        uint32_t isolated_world);
void        engine_view_clear_styles(EngineRuntime *rt, uint64_t vid);
void        engine_view_add_style(EngineRuntime *rt, uint64_t vid, const char *css);
void        engine_view_set_content_filter(EngineRuntime *rt, uint64_t vid,
                                           const char *store_dir,
                                           const char *filter_id,
                                           const char *rules_json);
void        engine_view_clear_content_filters(EngineRuntime *rt, uint64_t vid);
void        engine_view_find_search(EngineRuntime *rt, uint64_t vid,
                                    const char *text, uint32_t opts);
void        engine_view_find_next(EngineRuntime *rt, uint64_t vid);
void        engine_view_find_prev(EngineRuntime *rt, uint64_t vid);
void        engine_view_find_finish(EngineRuntime *rt, uint64_t vid);
const char *engine_view_find_text(EngineRuntime *rt, uint64_t vid);
void        engine_view_toggle_inspector(EngineRuntime *rt, uint64_t vid,
                                         uint32_t allowed);

/* Settings, TLS, and async policy/permission responses */
void        engine_set_bool_setting(EngineRuntime *rt, uint64_t vid,
                                    uint32_t setting_id, uint32_t val);
void        engine_set_int_setting(EngineRuntime *rt, uint64_t vid,
                                   uint32_t setting_id, int32_t val);
void        engine_set_str_setting(EngineRuntime *rt, uint64_t vid,
                                   uint32_t setting_id, const char *val);
void        engine_set_str_list_setting(EngineRuntime *rt, uint64_t vid,
                                        uint32_t setting_id,
                                        const char *joined_csv);
const char *engine_set_user_agent(EngineRuntime *rt, uint64_t vid,
                                  const char *full_ua, uint32_t append_surf_ua,
                                  const char *version);
void        engine_set_dark_mode(EngineRuntime *rt, uint32_t enabled);
void        engine_set_cookie_policy(EngineRuntime *rt, uint64_t vid, uint32_t policy);
void        engine_set_tls_strict(EngineRuntime *rt, uint64_t vid, uint32_t strict);
void        engine_set_cache_model(EngineRuntime *rt, uint64_t vid,
                                   uint32_t disk_cache);
void        engine_set_proxy(EngineRuntime *rt, uint64_t vid, uint32_t mode,
                             const char *default_uri, const char *ignore_csv,
                             const char *scheme_csv);
void        engine_set_itp(EngineRuntime *rt, uint64_t vid, uint32_t enabled);
uint32_t    engine_allow_tls_cert_file(EngineRuntime *rt, uint64_t vid,
                                       const char *cert_path, const char *host);
uint32_t    engine_get_tls_info(EngineRuntime *rt, uint64_t vid, uint32_t *out_err);
const char *engine_get_tls_pem(EngineRuntime *rt, uint64_t vid);
void        engine_clear_failed_cert(EngineRuntime *rt, uint64_t vid);
void        engine_policy_respond(EngineRuntime *rt, uint64_t decision_id,
                                  uint32_t use_decision);
void        engine_permission_respond(EngineRuntime *rt, uint64_t perm_id,
                                      uint32_t allow);

#endif
