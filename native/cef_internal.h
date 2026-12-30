#ifndef CEF_INTERNAL_H
#define CEF_INTERNAL_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "engine_vtable.h"

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "include/cef_api_hash.h"
#include "include/capi/cef_app_capi.h"
#include "include/capi/cef_browser_capi.h"
#include "include/capi/cef_client_capi.h"
#include "include/capi/cef_command_line_capi.h"
#include "include/capi/cef_display_handler_capi.h"
#include "include/capi/cef_frame_capi.h"
#include "include/capi/cef_life_span_handler_capi.h"
#include "include/capi/cef_load_handler_capi.h"
#include "include/capi/cef_render_handler_capi.h"
#include "include/capi/cef_request_capi.h"
#include "include/capi/cef_request_context_capi.h"
#include "include/capi/cef_request_handler_capi.h"
#include "include/capi/cef_resource_request_handler_capi.h"

#define CEF_EV_CAP              256
#define CEF_MAX_EXT_FDS         62
#define CEF_MAX_VIEWS           64
#define CEF_DRM_FORMAT_ARGB8888 0x34325241u
#define CEF_INTERNAL            __attribute__((visibility("hidden")))

typedef struct CefEventSlot {
    EngineEvent ev;
    char       *str0;
    char       *str1;
} CefEventSlot;

typedef struct CefUserScript {
    char    *code;
    uint32_t at_start;
    uint32_t all_frames;
} CefUserScript;

typedef struct CefViewSlot {
    uint64_t        id;
    EngineRuntime  *rt;
    cef_browser_t  *browser;
    cef_client_t   *client;
    int32_t         width, height;
    double          scale, zoom_level;
    uint32_t        bg_rgba;
    int             closing, destroyed;
    char           *pending_uri, *cur_uri, *find_text;
    uint32_t        find_opts;
    double          last_x, last_y;
    double          scroll_rem_x, scroll_rem_y;
    uint32_t        click_btn, click_time_ms;
    int             click_count;

    pthread_mutex_t frame_mu;
    uint8_t        *shm_buf;
    size_t          shm_cap;
    uint32_t        shm_w, shm_h;
    uint64_t        frame_seq;
    int             frame_dirty;

    CefUserScript  *scripts;
    size_t          n_scripts, cap_scripts;
    char          **styles;
    size_t          n_styles, cap_styles;

    pthread_mutex_t filter_mu;
    char          **blocked_domains;
    size_t          n_blocked, cap_blocked;
} CefViewSlot;

struct EngineRuntime {
    uint64_t        next_id;
    int             wakeup_pipe[2];
    int             initialized;
    uint32_t        dark_mode;
    uint32_t        bg_argb;
    char            root_cache_dir[512];
    char            ua_buf[512];

    pthread_mutex_t ev_mu;
    CefEventSlot    ring[CEF_EV_CAP];
    uint32_t        ev_head, ev_count;
    char           *cur_str0, *cur_str1;

    CefViewSlot    *views[CEF_MAX_VIEWS];
    size_t          n_views;
};

static inline void cef_add_ref(void *p) {
    if (p) { cef_base_ref_counted_t *b = (cef_base_ref_counted_t *)p; if (b->add_ref) b->add_ref(b); }
}

static inline void cef_release(void *p) {
    if (p) { cef_base_ref_counted_t *b = (cef_base_ref_counted_t *)p; if (b->release) b->release(b); }
}

/* Runtime, string, and handler helpers */
CEF_INTERNAL void          cef_cstr_set(cef_string_t *dst, const char *src);
CEF_INTERNAL char         *cef_str_to_cstr(const cef_string_t *src);
CEF_INTERNAL char         *cef_userfree_to_cstr(cef_string_userfree_t src);
CEF_INTERNAL void          cef_exec_js(cef_frame_t *frame, const char *code, const char *url);
CEF_INTERNAL void          cef_rt_wakeup(EngineRuntime *rt);
CEF_INTERNAL void          cef_rt_push_event(EngineRuntime *rt, const EngineEvent *ev,
                                             const char *s0, const char *s1);
CEF_INTERNAL CefViewSlot  *cef_rt_find_view(EngineRuntime *rt, uint64_t vid);
CEF_INTERNAL cef_app_t    *cef_app_create(void);
CEF_INTERNAL cef_client_t *cef_client_create(CefViewSlot *slot);
CEF_INTERNAL void          cef_client_detach_slot(cef_client_t *client);
CEF_INTERNAL void          cef_slot_inject_styles(CefViewSlot *slot, cef_frame_t *frame);
CEF_INTERNAL void          cef_slot_inject_scripts(CefViewSlot *slot, cef_frame_t *frame,
                                                   uint32_t at_start, int is_main);

/* View, input, frame, and content filter operations */
CEF_INTERNAL uint64_t    impl_cef_view_create(EngineRuntime *rt, uint32_t ephemeral,
                                              const char *cache_dir, const char *cookie_file,
                                              int32_t width, int32_t height, double scale);
CEF_INTERNAL void        impl_cef_view_resize(EngineRuntime *rt, uint64_t vid,
                                              int32_t width, int32_t height, double scale);
CEF_INTERNAL void        impl_cef_view_set_focus(EngineRuntime *rt, uint64_t vid, uint32_t focused);
CEF_INTERNAL void        impl_cef_view_destroy(EngineRuntime *rt, uint64_t vid);
CEF_INTERNAL uint64_t    impl_cef_view_page_id(EngineRuntime *rt, uint64_t vid);
CEF_INTERNAL void        impl_cef_input_key(EngineRuntime *rt, uint64_t vid, uint32_t pressed,
                                            uint32_t time_ms, uint32_t mods,
                                            uint32_t keycode, uint32_t keyval);
CEF_INTERNAL void        impl_cef_input_pointer_move(EngineRuntime *rt, uint64_t vid,
                                                     uint32_t time_ms, uint32_t mods,
                                                     double x, double y);
CEF_INTERNAL void        impl_cef_input_pointer_button(EngineRuntime *rt, uint64_t vid,
                                                       uint32_t pressed, uint32_t time_ms,
                                                       uint32_t mods, uint32_t button,
                                                       double x, double y);
CEF_INTERNAL void        impl_cef_input_pointer_leave(EngineRuntime *rt, uint64_t vid,
                                                      uint32_t time_ms, double x, double y);
CEF_INTERNAL void        impl_cef_input_scroll(EngineRuntime *rt, uint64_t vid,
                                               uint32_t time_ms, uint32_t mods,
                                               double dx, double dy, uint32_t precise,
                                               double x, double y);
CEF_INTERNAL uint32_t    impl_cef_frame_acquire(EngineRuntime *rt, uint64_t vid,
                                                EngineFrame *out_frame);
CEF_INTERNAL uint32_t    impl_cef_frame_copy_shm(EngineRuntime *rt, uint64_t vid,
                                                 uint8_t *dst, size_t dst_len);
CEF_INTERNAL void        impl_cef_frame_release(EngineRuntime *rt, uint64_t vid, uint64_t frame_id);
CEF_INTERNAL void        impl_cef_view_load_uri(EngineRuntime *rt, uint64_t vid, const char *uri);
CEF_INTERNAL void        impl_cef_view_load_alternate_html(EngineRuntime *rt, uint64_t vid,
                                                           const char *html, const char *uri);
CEF_INTERNAL const char *impl_cef_view_get_uri(EngineRuntime *rt, uint64_t vid);
CEF_INTERNAL void        impl_cef_view_reload(EngineRuntime *rt, uint64_t vid, uint32_t bypass);
CEF_INTERNAL void        impl_cef_view_stop_loading(EngineRuntime *rt, uint64_t vid);
CEF_INTERNAL void        impl_cef_view_go_back(EngineRuntime *rt, uint64_t vid);
CEF_INTERNAL void        impl_cef_view_go_forward(EngineRuntime *rt, uint64_t vid);
CEF_INTERNAL void        impl_cef_view_set_zoom(EngineRuntime *rt, uint64_t vid, double level);
CEF_INTERNAL double      impl_cef_view_get_zoom(EngineRuntime *rt, uint64_t vid);
CEF_INTERNAL void        impl_cef_view_eval_js(EngineRuntime *rt, uint64_t vid,
                                               const char *script, uint32_t iso);
CEF_INTERNAL void        impl_cef_view_set_background_color(EngineRuntime *rt, uint64_t vid,
                                                            uint32_t rgba);
CEF_INTERNAL void        impl_cef_view_clear_scripts(EngineRuntime *rt, uint64_t vid);
CEF_INTERNAL void        impl_cef_view_add_user_script(EngineRuntime *rt, uint64_t vid,
                                                       const char *script, uint32_t at_start,
                                                       uint32_t all_frames, uint32_t iso);
CEF_INTERNAL void        impl_cef_view_clear_styles(EngineRuntime *rt, uint64_t vid);
CEF_INTERNAL void        impl_cef_view_add_style(EngineRuntime *rt, uint64_t vid, const char *css);
CEF_INTERNAL void        impl_cef_view_find_search(EngineRuntime *rt, uint64_t vid,
                                                   const char *text, uint32_t opts);
CEF_INTERNAL void        impl_cef_view_find_next(EngineRuntime *rt, uint64_t vid);
CEF_INTERNAL void        impl_cef_view_find_prev(EngineRuntime *rt, uint64_t vid);
CEF_INTERNAL void        impl_cef_view_find_finish(EngineRuntime *rt, uint64_t vid);
CEF_INTERNAL const char *impl_cef_view_find_text(EngineRuntime *rt, uint64_t vid);
CEF_INTERNAL void        impl_cef_view_toggle_inspector(EngineRuntime *rt, uint64_t vid,
                                                        uint32_t allowed);
CEF_INTERNAL void        impl_cef_view_set_content_filter(EngineRuntime *rt, uint64_t vid,
                                                          const char *store_dir,
                                                          const char *filter_id,
                                                          const char *rules_json);
CEF_INTERNAL void        impl_cef_view_clear_content_filters(EngineRuntime *rt, uint64_t vid);

#endif
