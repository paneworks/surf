#ifndef WPE_INTERNAL_H
#define WPE_INTERNAL_H

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "engine_vtable.h"

#include <poll.h>
#include <stdint.h>

#include <gio/gio.h>
#include <glib.h>
#include <libsoup/soup.h>
#include <wpe/webkit.h>
#include <wpe/wpe-platform.h>

#define WPE_EV_CAP      256
#define WPE_MAX_EXT_FDS 62
#define WPE_INTERNAL    __attribute__((visibility("hidden")))

typedef struct EventSlot {
    EngineEvent ev;
    char       *str0;
    char       *str1;
} EventSlot;

typedef struct ViewSlot {
    uint64_t              id;
    EngineRuntime        *rt;
    WebKitWebView        *view;
    WPEView              *wpe_view;
    WPEToplevel          *toplevel;
    WebKitWebContext     *context;
    WebKitNetworkSession *session;
    WebKitHitTestResult  *mousepos;
    GTlsCertificate      *cert;
    GTlsCertificate      *failedcert;
    char                 *tls_pem;
    WPEBuffer            *pending_buf;
    WPEBuffer            *acquired_buf;
    WPEBuffer            *committed_buf;
    uint64_t              frame_seq;
    uint64_t              acquired_seq;
    int32_t               width;
    int32_t               height;
    double                scale;
    double                last_x;
    double                last_y;
    uint32_t              pointer_inside;
    uint32_t              owns_session_sig;
    SoupSession          *fetch_session;
    GCancellable         *fetch_cancel;
    WebKitColor           bg_color;
    uint32_t              has_bg_color;
    uint32_t              hide_background;
    uint32_t              has_content_handler;
} ViewSlot;

typedef struct PendingPolicy {
    uint64_t              id;
    WebKitPolicyDecision *decision;
} PendingPolicy;

typedef struct PendingPerm {
    uint64_t                 id;
    WebKitPermissionRequest *request;
} PendingPerm;

typedef struct DownloadCbData {
    EngineRuntime *rt;
    uint64_t       vid;
} DownloadCbData;

struct EngineRuntime {
    WPEDisplay    *display;
    uint64_t       next_id;

    EventSlot      ring[WPE_EV_CAP];
    uint32_t       ev_head;
    uint32_t       ev_count;
    char          *cur_str0;
    char          *cur_str1;

    GPtrArray     *views;
    GArray        *policies;
    GArray        *perms;

    GPollFD       *g_fds;
    int            g_fds_cap;
    struct pollfd *p_fds;
    int            p_fds_cap;

    WebKitUserContentFilterStore *filter_store;
    char                         *filter_store_dir;
    GCancellable                 *filter_cancel;
};

/* Custom WPEPlatform display/view helpers */
WPE_INTERNAL WPEDisplay *embed_display_new(void);
WPE_INTERNAL void        embed_view_attach_slot(WPEView *view, ViewSlot *slot);

/* Runtime helpers */
WPE_INTERNAL void      rt_push_event(EngineRuntime *rt, const EngineEvent *ev,
                                     const char *s0, const char *s1);
WPE_INTERNAL ViewSlot *rt_find_view(EngineRuntime *rt, uint64_t vid);
WPE_INTERNAL ViewSlot *rt_find_view_by_webkit(EngineRuntime *rt, WebKitWebView *wv);
WPE_INTERNAL uint64_t  rt_store_policy(EngineRuntime *rt, WebKitPolicyDecision *d);
WPE_INTERNAL uint64_t  rt_store_perm(EngineRuntime *rt, WebKitPermissionRequest *r);

/* Signal and view helpers */
WPE_INTERNAL void      connect_view_signals(ViewSlot *slot);
WPE_INTERNAL void      on_download_started(WebKitNetworkSession *sess,
                                           WebKitDownload *d, gpointer data);
WPE_INTERNAL ViewSlot *setup_view_slot(EngineRuntime *rt, WebKitWebView *view,
                                       int32_t width, int32_t height, double scale,
                                       uint32_t connect_downloads);
WPE_INTERNAL void      free_view_slot(ViewSlot *slot);
WPE_INTERNAL void      wpe_content_attach(ViewSlot *slot);
WPE_INTERNAL void      wpe_content_detach(ViewSlot *slot);

/* Vtable implementation entry points */
WPE_INTERNAL EngineRuntime *impl_engine_rt_new(void);
WPE_INTERNAL void           impl_engine_rt_free(EngineRuntime *rt);
WPE_INTERNAL const char    *impl_engine_rt_name(EngineRuntime *rt);
WPE_INTERNAL uint64_t       impl_engine_rt_poll_step(EngineRuntime *rt,
                                                     const int32_t *extra_fds,
                                                     size_t n_fds,
                                                     int32_t timeout_ms);
WPE_INTERNAL uint32_t       impl_engine_rt_next_event(EngineRuntime *rt,
                                                      EngineEvent *out_ev);
WPE_INTERNAL const char    *impl_engine_rt_event_str0(EngineRuntime *rt);
WPE_INTERNAL const char    *impl_engine_rt_event_str1(EngineRuntime *rt);

WPE_INTERNAL uint64_t impl_engine_view_create(EngineRuntime *rt, uint32_t ephemeral,
                                              const char *cache_dir,
                                              const char *cookie_file,
                                              int32_t width, int32_t height,
                                              double scale);
WPE_INTERNAL void     impl_engine_view_resize(EngineRuntime *rt, uint64_t vid,
                                              int32_t width, int32_t height,
                                              double scale);
WPE_INTERNAL void     impl_engine_view_set_focus(EngineRuntime *rt, uint64_t vid,
                                                 uint32_t focused);
WPE_INTERNAL void     impl_engine_view_destroy(EngineRuntime *rt, uint64_t vid);
WPE_INTERNAL uint64_t impl_engine_view_page_id(EngineRuntime *rt, uint64_t vid);

WPE_INTERNAL void impl_engine_input_key(EngineRuntime *rt, uint64_t vid,
                                        uint32_t pressed, uint32_t time_ms,
                                        uint32_t mods, uint32_t keycode,
                                        uint32_t keyval);
WPE_INTERNAL void impl_engine_input_pointer_move(EngineRuntime *rt, uint64_t vid,
                                                 uint32_t time_ms, uint32_t mods,
                                                 double x, double y);
WPE_INTERNAL void impl_engine_input_pointer_button(EngineRuntime *rt, uint64_t vid,
                                                   uint32_t pressed, uint32_t time_ms,
                                                   uint32_t mods, uint32_t button,
                                                   double x, double y);
WPE_INTERNAL void impl_engine_input_pointer_leave(EngineRuntime *rt, uint64_t vid,
                                                  uint32_t time_ms,
                                                  double x, double y);
WPE_INTERNAL void impl_engine_input_scroll(EngineRuntime *rt, uint64_t vid,
                                           uint32_t time_ms, uint32_t mods,
                                           double dx, double dy, uint32_t precise,
                                           double x, double y);

WPE_INTERNAL uint32_t impl_engine_frame_acquire(EngineRuntime *rt, uint64_t vid,
                                                EngineFrame *out_frame);
WPE_INTERNAL uint32_t impl_engine_frame_copy_shm(EngineRuntime *rt, uint64_t vid,
                                                 uint8_t *dst, size_t dst_len);
WPE_INTERNAL void     impl_engine_frame_release(EngineRuntime *rt, uint64_t vid,
                                                uint64_t frame_id);

WPE_INTERNAL void        impl_engine_view_load_uri(EngineRuntime *rt, uint64_t vid,
                                                   const char *uri);
WPE_INTERNAL void        impl_engine_view_load_alternate_html(EngineRuntime *rt,
                                                              uint64_t vid,
                                                              const char *html,
                                                              const char *content_uri);
WPE_INTERNAL const char *impl_engine_view_get_uri(EngineRuntime *rt, uint64_t vid);
WPE_INTERNAL void        impl_engine_view_reload(EngineRuntime *rt, uint64_t vid,
                                                 uint32_t bypass_cache);
WPE_INTERNAL void        impl_engine_view_stop_loading(EngineRuntime *rt, uint64_t vid);
WPE_INTERNAL void        impl_engine_view_go_back(EngineRuntime *rt, uint64_t vid);
WPE_INTERNAL void        impl_engine_view_go_forward(EngineRuntime *rt, uint64_t vid);
WPE_INTERNAL void        impl_engine_view_set_zoom(EngineRuntime *rt, uint64_t vid,
                                                   double level);
WPE_INTERNAL double      impl_engine_view_get_zoom(EngineRuntime *rt, uint64_t vid);
WPE_INTERNAL void        impl_engine_view_eval_js(EngineRuntime *rt, uint64_t vid,
                                                  const char *script,
                                                  uint32_t isolated_world);
WPE_INTERNAL void        impl_engine_view_set_background_color(EngineRuntime *rt,
                                                               uint64_t vid,
                                                               uint32_t rgba);
WPE_INTERNAL void        impl_engine_view_clear_scripts(EngineRuntime *rt, uint64_t vid);
WPE_INTERNAL void        impl_engine_view_add_user_script(EngineRuntime *rt,
                                                          uint64_t vid,
                                                          const char *script,
                                                          uint32_t at_start,
                                                          uint32_t all_frames,
                                                          uint32_t isolated_world);
WPE_INTERNAL void        impl_engine_view_clear_styles(EngineRuntime *rt, uint64_t vid);
WPE_INTERNAL void        impl_engine_view_add_style(EngineRuntime *rt, uint64_t vid,
                                                    const char *css);
WPE_INTERNAL void        impl_engine_view_set_content_filter(EngineRuntime *rt,
                                                             uint64_t vid,
                                                             const char *store_dir,
                                                             const char *filter_id,
                                                             const char *rules_json);
WPE_INTERNAL void        impl_engine_view_clear_content_filters(EngineRuntime *rt,
                                                                uint64_t vid);
WPE_INTERNAL void        impl_engine_view_find_search(EngineRuntime *rt, uint64_t vid,
                                                      const char *text, uint32_t opts);
WPE_INTERNAL void        impl_engine_view_find_next(EngineRuntime *rt, uint64_t vid);
WPE_INTERNAL void        impl_engine_view_find_prev(EngineRuntime *rt, uint64_t vid);
WPE_INTERNAL void        impl_engine_view_find_finish(EngineRuntime *rt, uint64_t vid);
WPE_INTERNAL const char *impl_engine_view_find_text(EngineRuntime *rt, uint64_t vid);
WPE_INTERNAL void        impl_engine_view_toggle_inspector(EngineRuntime *rt,
                                                           uint64_t vid,
                                                           uint32_t allowed);

WPE_INTERNAL void        impl_engine_set_bool_setting(EngineRuntime *rt, uint64_t vid,
                                                      uint32_t setting_id, uint32_t val);
WPE_INTERNAL void        impl_engine_set_int_setting(EngineRuntime *rt, uint64_t vid,
                                                     uint32_t setting_id, int32_t val);
WPE_INTERNAL void        impl_engine_set_str_setting(EngineRuntime *rt, uint64_t vid,
                                                     uint32_t setting_id, const char *val);
WPE_INTERNAL void        impl_engine_set_str_list_setting(EngineRuntime *rt, uint64_t vid,
                                                          uint32_t setting_id,
                                                          const char *joined_csv);
WPE_INTERNAL const char *impl_engine_set_user_agent(EngineRuntime *rt, uint64_t vid,
                                                    const char *full_ua,
                                                    uint32_t append_surf_ua,
                                                    const char *version);
WPE_INTERNAL void        impl_engine_set_dark_mode(EngineRuntime *rt, uint32_t enabled);
WPE_INTERNAL void        impl_engine_set_cookie_policy(EngineRuntime *rt, uint64_t vid,
                                                       uint32_t policy);
WPE_INTERNAL void        impl_engine_set_tls_strict(EngineRuntime *rt, uint64_t vid,
                                                    uint32_t strict);
WPE_INTERNAL void        impl_engine_set_cache_model(EngineRuntime *rt, uint64_t vid,
                                                     uint32_t disk_cache);
WPE_INTERNAL void        impl_engine_set_proxy(EngineRuntime *rt, uint64_t vid,
                                               uint32_t mode,
                                               const char *default_uri,
                                               const char *ignore_csv,
                                               const char *scheme_csv);
WPE_INTERNAL void        impl_engine_set_itp(EngineRuntime *rt, uint64_t vid,
                                             uint32_t enabled);
WPE_INTERNAL uint32_t    impl_engine_allow_tls_cert_file(EngineRuntime *rt, uint64_t vid,
                                                         const char *cert_path,
                                                         const char *host);
WPE_INTERNAL uint32_t    impl_engine_get_tls_info(EngineRuntime *rt, uint64_t vid,
                                                  uint32_t *out_err);
WPE_INTERNAL const char *impl_engine_get_tls_pem(EngineRuntime *rt, uint64_t vid);
WPE_INTERNAL void        impl_engine_clear_failed_cert(EngineRuntime *rt, uint64_t vid);
WPE_INTERNAL void        impl_engine_policy_respond(EngineRuntime *rt,
                                                    uint64_t decision_id,
                                                    uint32_t use_decision);
WPE_INTERNAL void        impl_engine_permission_respond(EngineRuntime *rt,
                                                        uint64_t perm_id,
                                                        uint32_t allow);

#endif
