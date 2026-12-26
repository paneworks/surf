#ifndef SURF_WEBKIT_H
#define SURF_WEBKIT_H

#include <stdint.h>

typedef struct SurfRuntime SurfRuntime;

typedef enum SurfEventKind {
    SURF_EV_NONE                = 0,
    SURF_EV_VIEW_CREATED        = 1,
    SURF_EV_READY_TO_SHOW       = 2,
    SURF_EV_LOAD_CHANGED        = 3,
    SURF_EV_PROGRESS            = 4,
    SURF_EV_TITLE               = 5,
    SURF_EV_MOUSE_TARGET        = 6,
    SURF_EV_KEY_MATCH           = 7,
    SURF_EV_BUTTON_MATCH        = 8,
    SURF_EV_DECIDE_POLICY       = 9,
    SURF_EV_PERMISSION_REQ      = 10,
    SURF_EV_TLS_FAILED          = 11,
    SURF_EV_INSECURE_CONTENT    = 12,
    SURF_EV_DOWNLOAD            = 13,
    SURF_EV_WEB_PROC_TERMINATED = 14,
    SURF_EV_CLOSE_VIEW          = 15,
    SURF_EV_DESTROY_WIN         = 16,
    SURF_EV_WINDOW_STATE        = 17,
    SURF_EV_ENTER_NOTIFY        = 18,
    SURF_EV_LEAVE_NOTIFY        = 19,
    SURF_EV_CLIPBOARD_TEXT      = 20,
    SURF_EV_OMNIBAR_CHANGED     = 21,
    SURF_EV_OMNIBAR_SUBMIT      = 22,
    SURF_EV_OMNIBAR_CANCEL      = 23
} SurfEventKind;

typedef enum SurfSettingId {
    SURF_SET_CARET_BROWSING         = 1,
    SURF_SET_DNS_PREFETCH           = 2,
    SURF_SET_FILE_URLS_CROSS_ACCESS = 3,
    SURF_SET_INSPECTOR              = 4,
    SURF_SET_JAVASCRIPT             = 5,
    SURF_SET_LOAD_IMAGES            = 6,
    SURF_SET_MEDIA_MANUAL_PLAY      = 7,
    SURF_SET_SITE_QUIRKS            = 8,
    SURF_SET_SMOOTH_SCROLLING       = 9,
    SURF_SET_SPELL_CHECKING         = 10,
    SURF_SET_WEBGL                  = 11,
    SURF_SET_DISK_CACHE_HTML5       = 12,
    SURF_SET_FONT_SIZE              = 13,
    SURF_SET_DEFAULT_CHARSET        = 14,
    SURF_SET_PREFERRED_LANGUAGES    = 15,
    SURF_SET_SPELL_LANGUAGES        = 16,
    SURF_SET_HIDE_BACKGROUND        = 17,
    SURF_SET_STRICT_JAVASCRIPT      = 18
} SurfSettingId;

typedef enum SurfLoadEvent {
    SURF_LOAD_STARTED    = 0,
    SURF_LOAD_REDIRECTED = 1,
    SURF_LOAD_COMMITTED  = 2,
    SURF_LOAD_FINISHED   = 3
} SurfLoadEvent;

typedef enum SurfPolicyType {
    SURF_POLICY_NAVIGATION = 0,
    SURF_POLICY_NEW_WINDOW = 1,
    SURF_POLICY_RESPONSE   = 2
} SurfPolicyType;

typedef enum SurfNavType {
    SURF_NAV_LINK_CLICKED     = 0,
    SURF_NAV_FORM_SUBMITTED   = 1,
    SURF_NAV_BACK_FORWARD     = 2,
    SURF_NAV_RELOAD           = 3,
    SURF_NAV_FORM_RESUBMITTED = 4,
    SURF_NAV_OTHER            = 5
} SurfNavType;

typedef enum SurfPermKind {
    SURF_PERM_UNKNOWN     = 0,
    SURF_PERM_GEOLOCATION = 1,
    SURF_PERM_AUDIO       = 2,
    SURF_PERM_VIDEO       = 3
} SurfPermKind;

typedef enum SurfHitContext {
    SURF_HIT_DOCUMENT  = 2,
    SURF_HIT_LINK      = 4,
    SURF_HIT_IMAGE     = 8,
    SURF_HIT_MEDIA     = 16,
    SURF_HIT_EDITABLE  = 32,
    SURF_HIT_SCROLLBAR = 64,
    SURF_HIT_SELECTION = 128,
    SURF_HIT_ANY       = 254
} SurfHitContext;

typedef enum SurfCookiePolicy {
    SURF_COOKIE_ACCEPT_ALWAYS         = 0,
    SURF_COOKIE_ACCEPT_NEVER          = 1,
    SURF_COOKIE_ACCEPT_NO_THIRD_PARTY = 2
} SurfCookiePolicy;

typedef enum SurfBackendKind {
    SURF_BACKEND_OTHER   = 0,
    SURF_BACKEND_WAYLAND = 1,
    SURF_BACKEND_X11     = 2
} SurfBackendKind;

typedef enum SurfTermReason {
    SURF_TERM_CRASHED         = 0,
    SURF_TERM_EXCEEDED_MEMORY = 1,
    SURF_TERM_BY_API          = 2
} SurfTermReason;

typedef enum SurfFindOpts {
    SURF_FIND_NONE             = 0,
    SURF_FIND_CASE_INSENSITIVE = 1,
    SURF_FIND_WRAP_AROUND      = 16
} SurfFindOpts;

typedef struct SurfEvent {
    uint32_t kind;
    uint32_t code;
    uint32_t flags;
    int32_t  ival;
    uint64_t client_id;
    uint64_t aux_id;
} SurfEvent;

/* Runtime lifecycle and unified GLib + POSIX poll */
SurfRuntime *surf_rt_new(const char *backend_hint);
void         surf_rt_free(SurfRuntime *rt);
uint32_t     surf_rt_backend_kind(SurfRuntime *rt);
uint64_t     surf_rt_poll_step(SurfRuntime *rt, const int32_t *extra_fds,
                               uint32_t n_extra_fds, int32_t timeout_ms);
uint32_t     surf_rt_next_event(SurfRuntime *rt, SurfEvent *out_ev);
const char  *surf_rt_event_str0(SurfRuntime *rt);
const char  *surf_rt_event_str1(SurfRuntime *rt);

/* Declarative key and mouse button match tables */
void surf_rt_set_kiosk(SurfRuntime *rt, uint32_t enabled);
void surf_rt_clear_binds(SurfRuntime *rt);
void surf_rt_add_key_bind(SurfRuntime *rt, uint32_t bind_id, uint32_t mod_mask,
                          uint32_t keyval);
void surf_rt_add_btn_bind(SurfRuntime *rt, uint32_t bind_id, uint32_t target_mask,
                          uint32_t mod_mask, uint32_t button, uint32_t stop_event);

/* Client and window lifecycle */
uint64_t surf_client_create(SurfRuntime *rt, uint32_t ephemeral,
                            const char *cache_dir, const char *cookie_file);
void     surf_client_show_window(SurfRuntime *rt, uint64_t cid,
                                 const char *wm_class, const char *role,
                                 int32_t width, int32_t height, uint32_t hide_bg);
void     surf_client_destroy_window(SurfRuntime *rt, uint64_t cid);
void     surf_client_stop_and_drop(SurfRuntime *rt, uint64_t cid);
uint64_t surf_client_page_id(SurfRuntime *rt, uint64_t cid);
void     surf_client_set_title(SurfRuntime *rt, uint64_t cid, const char *title);
void     surf_client_set_fullscreen(SurfRuntime *rt, uint64_t cid, uint32_t enabled);
void     surf_client_sync_display(SurfRuntime *rt, uint64_t cid);

/* View navigation, scripts, styles, search, zoom, print, inspector */
void        surf_view_load_uri(SurfRuntime *rt, uint64_t cid, const char *uri);
void        surf_view_load_alternate_html(SurfRuntime *rt, uint64_t cid,
                                          const char *html, const char *content_uri);
const char *surf_view_get_uri(SurfRuntime *rt, uint64_t cid);
void        surf_view_reload(SurfRuntime *rt, uint64_t cid, uint32_t bypass_cache);
void        surf_view_stop_loading(SurfRuntime *rt, uint64_t cid);
void        surf_view_go_back(SurfRuntime *rt, uint64_t cid);
void        surf_view_go_forward(SurfRuntime *rt, uint64_t cid);
void        surf_view_set_zoom(SurfRuntime *rt, uint64_t cid, double level);
double      surf_view_get_zoom(SurfRuntime *rt, uint64_t cid);
void        surf_view_eval_js(SurfRuntime *rt, uint64_t cid, const char *script,
                              uint32_t isolated_world);
void        surf_view_clear_styles(SurfRuntime *rt, uint64_t cid);
void        surf_view_add_style(SurfRuntime *rt, uint64_t cid, const char *css);
void        surf_view_find_search(SurfRuntime *rt, uint64_t cid, const char *text,
                                  uint32_t opts);
void        surf_view_find_next(SurfRuntime *rt, uint64_t cid);
void        surf_view_find_prev(SurfRuntime *rt, uint64_t cid);
void        surf_view_find_finish(SurfRuntime *rt, uint64_t cid);
const char *surf_view_find_text(SurfRuntime *rt, uint64_t cid);
void        surf_view_print(SurfRuntime *rt, uint64_t cid);
void        surf_view_toggle_inspector(SurfRuntime *rt, uint64_t cid, uint32_t allowed);

/* Settings, context, cookies, TLS, certificates, clipboard */
void        surf_set_bool_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id,
                                  uint32_t val);
void        surf_set_int_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id,
                                 int32_t val);
void        surf_set_str_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id,
                                 const char *val);
void        surf_set_str_list_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id,
                                      const char *joined_csv);
const char *surf_set_user_agent(SurfRuntime *rt, uint64_t cid, const char *full_ua,
                                uint32_t append_surf_ua, const char *version);
void        surf_set_dark_mode(SurfRuntime *rt, uint32_t enabled);
void        surf_set_cookie_policy(SurfRuntime *rt, uint64_t cid, uint32_t policy);
void        surf_set_tls_strict(SurfRuntime *rt, uint64_t cid, uint32_t strict);
void        surf_set_cache_model(SurfRuntime *rt, uint64_t cid, uint32_t disk_cache);
uint32_t    surf_allow_tls_cert_file(SurfRuntime *rt, uint64_t cid,
                                     const char *cert_path, const char *host);
uint32_t    surf_get_tls_info(SurfRuntime *rt, uint64_t cid, uint32_t *out_err_flags);
void        surf_clear_failed_cert(SurfRuntime *rt, uint64_t cid);
void        surf_show_cert_dialog(SurfRuntime *rt, uint64_t cid);
void        surf_clipboard_set(SurfRuntime *rt, const char *text,
                               uint32_t primary_selection);
void        surf_clipboard_request(SurfRuntime *rt, uint64_t cid,
                                   uint32_t primary_selection);

/* Async policy and permission responses */
void surf_policy_respond(SurfRuntime *rt, uint64_t decision_id, uint32_t use_decision);
void surf_permission_respond(SurfRuntime *rt, uint64_t perm_id, uint32_t allow);

/* Overlay UI, omnibar, and styling */
void     surf_ui_apply_css(SurfRuntime *rt, const char *css);
void     surf_ui_set_progress(SurfRuntime *rt, uint64_t cid, int32_t pct);
void     surf_ui_set_status(SurfRuntime *rt, uint64_t cid, const char *text,
                            uint32_t visible);
void     surf_ui_omnibar_open(SurfRuntime *rt, uint64_t cid, const char *initial_text,
                              const char *badge_text, const char *hint_text,
                              uint32_t mode);
void     surf_ui_omnibar_close(SurfRuntime *rt, uint64_t cid);
void     surf_ui_omnibar_clear_items(SurfRuntime *rt, uint64_t cid);
void     surf_ui_omnibar_add_item(SurfRuntime *rt, uint64_t cid, const char *tag,
                                  const char *title, const char *subtitle);
uint32_t surf_ui_omnibar_is_open(SurfRuntime *rt, uint64_t cid);

#endif
