#ifndef SURF_WEBKIT_INTERNAL_H
#define SURF_WEBKIT_INTERNAL_H

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef GCR_API_SUBJECT_TO_CHANGE
#define GCR_API_SUBJECT_TO_CHANGE
#endif

#include "surf_webkit_impl.h"

#include <poll.h>
#include <stdint.h>

#include <gdk/gdk.h>
#include <gdk/gdkkeysyms.h>
#include <gcr/gcr.h>
#include <glib.h>
#include <gtk/gtk.h>
#include <pango/pango.h>
#include <webkit2/webkit2.h>

#define SURF_EV_CAP       256
#define SURF_MAX_EXT_FDS  62
#define SURF_CLEANMASK(m) ((m) & (GDK_CONTROL_MASK | GDK_SHIFT_MASK | GDK_MOD1_MASK))
#define SURF_INTERNAL     __attribute__((visibility("hidden")))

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
    uint64_t             id;
    SurfRuntime         *rt;
    WebKitWebView       *view;
    GtkWidget           *win;
    GtkWidget           *overlay;
    GtkWidget           *progress_bar;
    GtkWidget           *status_pill;
    GtkWidget           *omni_backdrop;
    GtkWidget           *omni_box;
    GtkWidget           *omni_badge;
    GtkWidget           *omni_hint;
    GtkWidget           *omni_entry;
    GtkWidget           *omni_scroll;
    GtkWidget           *omni_list;
    uint32_t             omni_open;
    uint32_t             omni_mode;
    uint32_t             omni_suppress_change;
    WebKitWebContext    *context;
    WebKitHitTestResult *mousepos;
    GTlsCertificate     *cert;
    GTlsCertificate     *failedcert;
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
    uint32_t        backend_kind;
    uint32_t        kiosk_mode;
    uint64_t        next_id;

    EventSlot       ring[SURF_EV_CAP];
    uint32_t        ev_head;
    uint32_t        ev_count;
    char           *cur_str0;
    char           *cur_str1;

    GPtrArray      *clients;
    GArray         *policies;
    GArray         *perms;
    GArray         *key_binds;
    GArray         *btn_binds;

    GPollFD        *g_fds;
    int             g_fds_cap;
    struct pollfd  *p_fds;
    int             p_fds_cap;

    GtkCssProvider *css_provider;
};

/* Runtime helpers */
SURF_INTERNAL void        rt_push_event(SurfRuntime *rt, const SurfEvent *ev,
                                        const char *s0, const char *s1);
SURF_INTERNAL ClientSlot *rt_find_client(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL uint64_t    rt_store_policy(SurfRuntime *rt, WebKitPolicyDecision *d);
SURF_INTERNAL uint64_t    rt_store_perm(SurfRuntime *rt, WebKitPermissionRequest *r);

/* Signal helpers */
SURF_INTERNAL void     connect_view_signals(ClientSlot *slot);
SURF_INTERNAL void     on_download_started(WebKitWebContext *wc, WebKitDownload *d,
                                           gpointer data);
SURF_INTERNAL void     on_destroy_win(GtkWidget *w, gpointer data);
SURF_INTERNAL gboolean on_win_event(GtkWidget *w, GdkEvent *e, gpointer data);
SURF_INTERNAL void     on_clipboard_text(GtkClipboard *cb, const gchar *text,
                                         gpointer data);

/* Client helpers */
SURF_INTERNAL void free_client_slot(ClientSlot *slot);

/* Overlay UI and omnibar helpers */
SURF_INTERNAL void     build_client_overlay(ClientSlot *slot, GtkWidget *win);
SURF_INTERNAL void     omnibar_close_local(ClientSlot *slot);
SURF_INTERNAL void     omnibar_move_selection(ClientSlot *slot, int delta);
SURF_INTERNAL gboolean on_omni_backdrop_press(GtkWidget *w, GdkEventButton *e,
                                              gpointer data);
SURF_INTERNAL gboolean on_omni_entry_key(GtkWidget *w, GdkEventKey *e, gpointer data);
SURF_INTERNAL void     on_omni_entry_changed(GtkEditable *editable, gpointer data);
SURF_INTERNAL void     on_omni_row_activated(GtkListBox *box, GtkListBoxRow *row,
                                             gpointer data);

/* Vtable implementation entry points */
SURF_INTERNAL SurfRuntime *impl_surf_rt_new(const char *backend_hint);
SURF_INTERNAL void         impl_surf_rt_free(SurfRuntime *rt);
SURF_INTERNAL uint32_t     impl_surf_rt_backend_kind(SurfRuntime *rt);
SURF_INTERNAL uint64_t     impl_surf_rt_poll_step(SurfRuntime *rt, const int32_t *extra_fds,
                                                  uint32_t n_extra_fds, int32_t timeout_ms);
SURF_INTERNAL uint32_t     impl_surf_rt_next_event(SurfRuntime *rt, SurfEvent *out_ev);
SURF_INTERNAL const char  *impl_surf_rt_event_str0(SurfRuntime *rt);
SURF_INTERNAL const char  *impl_surf_rt_event_str1(SurfRuntime *rt);
SURF_INTERNAL void         impl_surf_rt_set_kiosk(SurfRuntime *rt, uint32_t enabled);
SURF_INTERNAL void         impl_surf_rt_clear_binds(SurfRuntime *rt);
SURF_INTERNAL void         impl_surf_rt_add_key_bind(SurfRuntime *rt, uint32_t bind_id,
                                                     uint32_t mod_mask, uint32_t keyval);
SURF_INTERNAL void         impl_surf_rt_add_btn_bind(SurfRuntime *rt, uint32_t bind_id,
                                                     uint32_t target_mask, uint32_t mod_mask,
                                                     uint32_t button, uint32_t stop_event);

SURF_INTERNAL uint64_t impl_surf_client_create(SurfRuntime *rt, uint32_t ephemeral,
                                               const char *cache_dir, const char *cookie_file);
SURF_INTERNAL void     impl_surf_client_show_window(SurfRuntime *rt, uint64_t cid,
                                                    const char *wm_class, const char *role,
                                                    int32_t width, int32_t height,
                                                    uint32_t hide_bg);
SURF_INTERNAL void     impl_surf_client_destroy_window(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void     impl_surf_client_stop_and_drop(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL uint64_t impl_surf_client_page_id(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void     impl_surf_client_set_title(SurfRuntime *rt, uint64_t cid,
                                                  const char *title);
SURF_INTERNAL void     impl_surf_client_set_fullscreen(SurfRuntime *rt, uint64_t cid,
                                                       uint32_t enabled);
SURF_INTERNAL void     impl_surf_client_sync_display(SurfRuntime *rt, uint64_t cid);

SURF_INTERNAL void        impl_surf_view_load_uri(SurfRuntime *rt, uint64_t cid,
                                                  const char *uri);
SURF_INTERNAL void        impl_surf_view_load_alternate_html(SurfRuntime *rt, uint64_t cid,
                                                             const char *html,
                                                             const char *content_uri);
SURF_INTERNAL const char *impl_surf_view_get_uri(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void        impl_surf_view_reload(SurfRuntime *rt, uint64_t cid,
                                                uint32_t bypass_cache);
SURF_INTERNAL void        impl_surf_view_stop_loading(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void        impl_surf_view_go_back(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void        impl_surf_view_go_forward(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void        impl_surf_view_set_zoom(SurfRuntime *rt, uint64_t cid, double level);
SURF_INTERNAL double      impl_surf_view_get_zoom(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void        impl_surf_view_eval_js(SurfRuntime *rt, uint64_t cid,
                                                 const char *script, uint32_t isolated_world);
SURF_INTERNAL void        impl_surf_view_clear_styles(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void        impl_surf_view_add_style(SurfRuntime *rt, uint64_t cid,
                                                   const char *css);
SURF_INTERNAL void        impl_surf_view_find_search(SurfRuntime *rt, uint64_t cid,
                                                     const char *text, uint32_t opts);
SURF_INTERNAL void        impl_surf_view_find_next(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void        impl_surf_view_find_prev(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void        impl_surf_view_find_finish(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL const char *impl_surf_view_find_text(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void        impl_surf_view_print(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void        impl_surf_view_toggle_inspector(SurfRuntime *rt, uint64_t cid,
                                                          uint32_t allowed);

SURF_INTERNAL void        impl_surf_set_bool_setting(SurfRuntime *rt, uint64_t cid,
                                                     uint32_t setting_id, uint32_t val);
SURF_INTERNAL void        impl_surf_set_int_setting(SurfRuntime *rt, uint64_t cid,
                                                    uint32_t setting_id, int32_t val);
SURF_INTERNAL void        impl_surf_set_str_setting(SurfRuntime *rt, uint64_t cid,
                                                    uint32_t setting_id, const char *val);
SURF_INTERNAL void        impl_surf_set_str_list_setting(SurfRuntime *rt, uint64_t cid,
                                                         uint32_t setting_id,
                                                         const char *joined_csv);
SURF_INTERNAL const char *impl_surf_set_user_agent(SurfRuntime *rt, uint64_t cid,
                                                   const char *full_ua,
                                                   uint32_t append_surf_ua,
                                                   const char *version);
SURF_INTERNAL void        impl_surf_set_dark_mode(SurfRuntime *rt, uint32_t enabled);
SURF_INTERNAL void        impl_surf_set_cookie_policy(SurfRuntime *rt, uint64_t cid,
                                                      uint32_t policy);
SURF_INTERNAL void        impl_surf_set_tls_strict(SurfRuntime *rt, uint64_t cid,
                                                   uint32_t strict);
SURF_INTERNAL void        impl_surf_set_cache_model(SurfRuntime *rt, uint64_t cid,
                                                    uint32_t disk_cache);
SURF_INTERNAL uint32_t    impl_surf_allow_tls_cert_file(SurfRuntime *rt, uint64_t cid,
                                                        const char *cert_path,
                                                        const char *host);
SURF_INTERNAL uint32_t    impl_surf_get_tls_info(SurfRuntime *rt, uint64_t cid,
                                                 uint32_t *out_err_flags);
SURF_INTERNAL void        impl_surf_clear_failed_cert(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void        impl_surf_show_cert_dialog(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void        impl_surf_clipboard_set(SurfRuntime *rt, const char *text,
                                                  uint32_t primary_selection);
SURF_INTERNAL void        impl_surf_clipboard_request(SurfRuntime *rt, uint64_t cid,
                                                      uint32_t primary_selection);
SURF_INTERNAL void        impl_surf_policy_respond(SurfRuntime *rt, uint64_t decision_id,
                                                   uint32_t use_decision);
SURF_INTERNAL void        impl_surf_permission_respond(SurfRuntime *rt, uint64_t perm_id,
                                                       uint32_t allow);

SURF_INTERNAL void     impl_surf_ui_apply_css(SurfRuntime *rt, const char *css);
SURF_INTERNAL void     impl_surf_ui_set_progress(SurfRuntime *rt, uint64_t cid, int32_t pct);
SURF_INTERNAL void     impl_surf_ui_set_status(SurfRuntime *rt, uint64_t cid,
                                               const char *text, uint32_t visible);
SURF_INTERNAL void     impl_surf_ui_omnibar_open(SurfRuntime *rt, uint64_t cid,
                                                 const char *initial_text,
                                                 const char *badge_text,
                                                 const char *hint_text, uint32_t mode);
SURF_INTERNAL void     impl_surf_ui_omnibar_close(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void     impl_surf_ui_omnibar_clear_items(SurfRuntime *rt, uint64_t cid);
SURF_INTERNAL void     impl_surf_ui_omnibar_add_item(SurfRuntime *rt, uint64_t cid,
                                                     const char *tag, const char *title,
                                                     const char *subtitle);
SURF_INTERNAL uint32_t impl_surf_ui_omnibar_is_open(SurfRuntime *rt, uint64_t cid);

#endif
