#include "cef_internal.h"

#include <ctype.h>

#define CEF_IMPL_RC(T, p, dtor) \
    static void CEF_CALLBACK p##_add(cef_base_ref_counted_t *b) { __atomic_fetch_add(&((T *)b)->refs, 1, __ATOMIC_RELAXED); } \
    static int  CEF_CALLBACK p##_rel(cef_base_ref_counted_t *b) { T *o = (T *)b; if (__atomic_sub_fetch(&o->refs, 1, __ATOMIC_ACQ_REL) == 0) { dtor(o); return 1; } return 0; } \
    static int  CEF_CALLBACK p##_one(cef_base_ref_counted_t *b) { return __atomic_load_n(&((T *)b)->refs, __ATOMIC_ACQUIRE) == 1; } \
    static int  CEF_CALLBACK p##_any(cef_base_ref_counted_t *b) { return __atomic_load_n(&((T *)b)->refs, __ATOMIC_ACQUIRE) > 0; }

#define CEF_INIT_BASE(o, ct, p) do { \
    (o)->cef.base.size = sizeof(ct); (o)->cef.base.add_ref = p##_add; (o)->cef.base.release = p##_rel; \
    (o)->cef.base.has_one_ref = p##_one; (o)->cef.base.has_at_least_one_ref = p##_any; (o)->refs = 1; \
} while (0)

typedef struct { cef_app_t cef; int refs; } SurfCefApp;
typedef struct { cef_render_handler_t cef; int refs; CefViewSlot *slot; } SurfCefRenderHandler;
typedef struct { cef_life_span_handler_t cef; int refs; CefViewSlot *slot; } SurfCefLifeSpanHandler;
typedef struct { cef_load_handler_t cef; int refs; CefViewSlot *slot; } SurfCefLoadHandler;
typedef struct { cef_display_handler_t cef; int refs; CefViewSlot *slot; } SurfCefDisplayHandler;
typedef struct { cef_resource_request_handler_t cef; int refs; CefViewSlot *slot; } SurfCefResourceRequestHandler;
typedef struct { cef_request_handler_t cef; int refs; CefViewSlot *slot; SurfCefResourceRequestHandler *rr; } SurfCefRequestHandler;
typedef struct {
    cef_client_t cef; int refs; CefViewSlot *slot;
    SurfCefRenderHandler *render; SurfCefLifeSpanHandler *lifespan; SurfCefLoadHandler *load;
    SurfCefDisplayHandler *display; SurfCefRequestHandler *request; SurfCefResourceRequestHandler *rr;
} SurfCefClient;

static void free_simple(void *o) { free(o); }
static void req_dtor(SurfCefRequestHandler *o) { cef_release(o->rr); free(o); }
static void cli_dtor(SurfCefClient *c) {
    cef_release(c->render); cef_release(c->lifespan); cef_release(c->load);
    cef_release(c->display); cef_release(c->request); cef_release(c->rr); free(c);
}

CEF_IMPL_RC(SurfCefApp, app, free_simple)
CEF_IMPL_RC(SurfCefRenderHandler, rnd, free_simple)
CEF_IMPL_RC(SurfCefLifeSpanHandler, lsp, free_simple)
CEF_IMPL_RC(SurfCefLoadHandler, lod, free_simple)
CEF_IMPL_RC(SurfCefDisplayHandler, dsp, free_simple)
CEF_IMPL_RC(SurfCefResourceRequestHandler, rrh, free_simple)
CEF_IMPL_RC(SurfCefRequestHandler, req, req_dtor)
CEF_IMPL_RC(SurfCefClient, cli, cli_dtor)

static void push_ev(CefViewSlot *s, uint32_t kind, uint32_t code, uint32_t flags,
                    int32_t ival, const char *s0, const char *s1) {
    if (!s || s->destroyed) return;
    EngineEvent ev = { kind, code, flags, ival, s->id, 0 };
    cef_rt_push_event(s->rt, &ev, s0, s1);
}

/* DOM style and user-script injection */

void cef_slot_inject_styles(CefViewSlot *slot, cef_frame_t *frame) {
    static const char k_hd[] = "(function(){var id='__surf-cef-css',s=document.getElementById(id),c=\"";
    static const char k_tl[] = "\";if(!c){if(s)s.remove();return;}if(!s){var p=document.head||document.documentElement;if(!p)return;s=document.createElement('style');s.id=id;p.appendChild(s);}s.textContent=c;})();";
    size_t total = sizeof(k_hd) + sizeof(k_tl) + 16, i;
    char *js, *out;
    if (!slot || !frame) return;
    for (i = 0; i < slot->n_styles; ++i) total += strlen(slot->styles[i]) * 4u + 4u;
    if (!(js = (char *)malloc(total))) return;
    memcpy(js, k_hd, sizeof(k_hd) - 1u);
    out = js + sizeof(k_hd) - 1u;
    for (i = 0; i < slot->n_styles; ++i) {
        const unsigned char *p = (const unsigned char *)slot->styles[i];
        if (i > 0) { *out++ = '\\'; *out++ = 'n'; }
        for (; *p; ++p) {
            if (*p == '\\' || *p == '"') { *out++ = '\\'; *out++ = (char)*p; }
            else if (*p == '\n') { *out++ = '\\'; *out++ = 'n'; }
            else if (*p == '\r') { *out++ = '\\'; *out++ = 'r'; }
            else if (*p == '<') { memcpy(out, "\\x3c", 4); out += 4; }
            else *out++ = (char)*p;
        }
    }
    memcpy(out, k_tl, sizeof(k_tl));
    cef_exec_js(frame, js, "surf://style");
    free(js);
}

void cef_slot_inject_scripts(CefViewSlot *slot, cef_frame_t *frame,
                             uint32_t at_start, int is_main) {
    size_t i;
    if (!slot || !frame) return;
    for (i = 0; i < slot->n_scripts; ++i)
        if (slot->scripts[i].at_start == at_start && (is_main || slot->scripts[i].all_frames))
            cef_exec_js(frame, slot->scripts[i].code, "surf://user-script");
}

/* App command-line switches */

static void append_sw(cef_command_line_t *cmd, const char *k, const char *v) {
    cef_string_t sk, sv;
    cef_cstr_set(&sk, k);
    if (v) { cef_cstr_set(&sv, v); cmd->append_switch_with_value(cmd, &sk, &sv); cef_string_clear(&sv); }
    else cmd->append_switch(cmd, &sk);
    cef_string_clear(&sk);
}
static void CEF_CALLBACK app_before_cmdline(cef_app_t *self, const cef_string_t *pt,
                                            cef_command_line_t *cmd) {
    (void)self; (void)pt;
    if (!cmd) return;
    append_sw(cmd, "no-sandbox", NULL); append_sw(cmd, "disable-gpu-sandbox", NULL);
    append_sw(cmd, "autoplay-policy", "no-user-gesture-required");
    append_sw(cmd, "ozone-platform", "headless"); append_sw(cmd, "disable-dev-shm-usage", NULL);
    append_sw(cmd, "password-store", "basic"); append_sw(cmd, "use-mock-keychain", NULL);
    append_sw(cmd, "change-stack-guard-on-fork", "disable");
    append_sw(cmd, "disable-smooth-scrolling", NULL);
    append_sw(cmd, "disable-features", "OptimizationGuideOnDeviceModel,OnDeviceModelService");
    cef_release(cmd);
}
cef_app_t *cef_app_create(void) {
    SurfCefApp *a = (SurfCefApp *)calloc(1, sizeof(*a));
    if (!a) return NULL;
    CEF_INIT_BASE(a, cef_app_t, app);
    a->cef.on_before_command_line_processing = app_before_cmdline;
    return &a->cef;
}

/* Render, LifeSpan, Load, Display, and Request callbacks */

static void CEF_CALLBACK rnd_view_rect(cef_render_handler_t *self, cef_browser_t *b, cef_rect_t *r) {
    CefViewSlot *s = ((SurfCefRenderHandler *)self)->slot;
    *r = (cef_rect_t){ 0, 0, (s && s->width > 0) ? s->width : 1, (s && s->height > 0) ? s->height : 1 };
    cef_release(b);
}
static int CEF_CALLBACK rnd_screen_pt(cef_render_handler_t *self, cef_browser_t *b,
                                      int vx, int vy, int *sx, int *sy) {
    (void)self; if (sx) *sx = vx; if (sy) *sy = vy; cef_release(b); return 1;
}
static int CEF_CALLBACK rnd_screen_info(cef_render_handler_t *self, cef_browser_t *b,
                                        cef_screen_info_t *info) {
    CefViewSlot *s = ((SurfCefRenderHandler *)self)->slot;
    int w = (s && s->width > 0) ? s->width : 1, h = (s && s->height > 0) ? s->height : 1;
    info->size = sizeof(cef_screen_info_t);
    info->device_scale_factor = (s && s->scale > 0.0) ? (float)s->scale : 1.0f;
    info->depth = 32; info->depth_per_component = 8; info->is_monochrome = 0;
    info->rect = info->available_rect = (cef_rect_t){ 0, 0, w, h };
    cef_release(b); return 1;
}

static void CEF_CALLBACK rnd_on_paint(cef_render_handler_t *self, cef_browser_t *b,
                                      cef_paint_element_type_t type, size_t nr,
                                      const cef_rect_t *rects, const void *buf, int w, int h) {
    CefViewSlot *s = ((SurfCefRenderHandler *)self)->slot;
    (void)nr; (void)rects;
    if (s && !s->destroyed && type == PET_VIEW && buf && w > 0 && h > 0) {
        size_t bytes = (size_t)w * (size_t)h * 4u;
        int ok = 0;
        pthread_mutex_lock(&s->frame_mu);
        if (bytes > s->shm_cap) {
            uint8_t *nb = (uint8_t *)realloc(s->shm_buf, bytes);
            if (nb) { s->shm_buf = nb; s->shm_cap = bytes; }
        }
        if (s->shm_buf && bytes <= s->shm_cap) {
            memcpy(s->shm_buf, buf, bytes);
            s->shm_w = (uint32_t)w; s->shm_h = (uint32_t)h;
            s->frame_seq++; s->frame_dirty = 1; ok = 1;
        }
        pthread_mutex_unlock(&s->frame_mu);
        if (ok) push_ev(s, ENGINE_EV_FRAME_READY, 0, 0, 0, NULL, NULL);
    }
    cef_release(b);
}

static int CEF_CALLBACK lsp_before_popup(cef_life_span_handler_t *self, cef_browser_t *b,
    cef_frame_t *f, int pid, const cef_string_t *url, const cef_string_t *fname,
    cef_window_open_disposition_t disp, int ug, const cef_popup_features_t *pf,
    cef_window_info_t *wi, cef_client_t **cli, cef_browser_settings_t *bs,
    cef_dictionary_value_t **ex, int *nojs) {
    CefViewSlot *s = ((SurfCefLifeSpanHandler *)self)->slot;
    (void)pid;(void)disp;(void)ug;(void)pf;(void)wi;(void)cli;(void)bs;(void)ex;(void)nojs;
    if (s && !s->destroyed) {
        char *u = cef_str_to_cstr(url), *fn = cef_str_to_cstr(fname);
        push_ev(s, ENGINE_EV_DECIDE_POLICY, ENGINE_POLICY_NEW_WINDOW,
                (fn && fn[0]) ? ENGINE_POLICY_HAS_FRAME_NAME : 0u, ENGINE_NAV_LINK_CLICKED, u, fn);
        free(u); free(fn);
    }
    cef_release(b); cef_release(f);
    return 1;
}

static void CEF_CALLBACK lsp_after_created(cef_life_span_handler_t *self, cef_browser_t *b) {
    CefViewSlot *s = ((SurfCefLifeSpanHandler *)self)->slot;
    cef_browser_host_t *host;
    if (!s || s->destroyed) { cef_release(b); return; }
    if (s->browser) cef_release(s->browser);
    s->browser = b;
    if ((host = b->get_host(b)) != NULL) {
        host->was_resized(host); host->set_focus(host, 1); cef_release(host);
    }
    if (s->pending_uri && s->pending_uri[0]) {
        cef_frame_t *mf = b->get_main_frame(b);
        if (mf) {
            cef_string_t u; cef_cstr_set(&u, s->pending_uri);
            mf->load_url(mf, &u); cef_string_clear(&u); cef_release(mf);
        }
        free(s->pending_uri); s->pending_uri = NULL;
    }
    push_ev(s, ENGINE_EV_READY_TO_SHOW, 0, 0, 0, NULL, NULL);
}

static int CEF_CALLBACK lsp_do_close(cef_life_span_handler_t *self, cef_browser_t *b) {
    CefViewSlot *s = ((SurfCefLifeSpanHandler *)self)->slot;
    if (s && !s->closing) push_ev(s, ENGINE_EV_CLOSE_VIEW, 0, 0, 0, NULL, NULL);
    cef_release(b); return 0;
}
static void CEF_CALLBACK lsp_before_close(cef_life_span_handler_t *self, cef_browser_t *b) {
    CefViewSlot *s = ((SurfCefLifeSpanHandler *)self)->slot;
    if (s && s->browser) { cef_release(s->browser); s->browser = NULL; }
    cef_release(b);
}

static void CEF_CALLBACK lod_start(cef_load_handler_t *self, cef_browser_t *b,
                                   cef_frame_t *f, cef_transition_type_t t) {
    CefViewSlot *s = ((SurfCefLoadHandler *)self)->slot;
    int main_f = f ? f->is_main(f) : 0;
    (void)t;
    if (s && !s->destroyed && f) {
        if (main_f) {
            free(s->cur_uri); s->cur_uri = cef_userfree_to_cstr(f->get_url(f));
            push_ev(s, ENGINE_EV_LOAD_CHANGED, ENGINE_LOAD_COMMITTED, 0, 0, s->cur_uri, NULL);
            cef_slot_inject_styles(s, f);
        }
        cef_slot_inject_scripts(s, f, 1u, main_f);
    }
    cef_release(b); cef_release(f);
}

static void CEF_CALLBACK lod_end(cef_load_handler_t *self, cef_browser_t *b,
                                 cef_frame_t *f, int status) {
    CefViewSlot *s = ((SurfCefLoadHandler *)self)->slot;
    int main_f = f ? f->is_main(f) : 0;
    (void)status;
    if (s && !s->destroyed && f) {
        if (main_f) {
            free(s->cur_uri); s->cur_uri = cef_userfree_to_cstr(f->get_url(f));
            cef_slot_inject_styles(s, f); cef_slot_inject_scripts(s, f, 0u, 1);
            push_ev(s, ENGINE_EV_LOAD_CHANGED, ENGINE_LOAD_FINISHED, 0, 0, s->cur_uri, NULL);
        } else cef_slot_inject_scripts(s, f, 0u, 0);
    }
    cef_release(b); cef_release(f);
}

static void CEF_CALLBACK dsp_address(cef_display_handler_t *self, cef_browser_t *b,
                                     cef_frame_t *f, const cef_string_t *url) {
    CefViewSlot *s = ((SurfCefDisplayHandler *)self)->slot;
    if (s && !s->destroyed && f && f->is_main(f)) { free(s->cur_uri); s->cur_uri = cef_str_to_cstr(url); }
    cef_release(b); cef_release(f);
}

static void CEF_CALLBACK dsp_title(cef_display_handler_t *self, cef_browser_t *b, const cef_string_t *t) {
    char *c = cef_str_to_cstr(t);
    push_ev(((SurfCefDisplayHandler *)self)->slot, ENGINE_EV_TITLE, 0, 0, 0, c, NULL);
    free(c); cef_release(b);
}
static void CEF_CALLBACK dsp_status(cef_display_handler_t *self, cef_browser_t *b, const cef_string_t *v) {
    char *c = cef_str_to_cstr(v);
    push_ev(((SurfCefDisplayHandler *)self)->slot, ENGINE_EV_MOUSE_TARGET, 0,
            (c && c[0]) ? ENGINE_HIT_LINK : ENGINE_HIT_DOCUMENT, 0, c, "");
    free(c); cef_release(b);
}
static void CEF_CALLBACK dsp_progress(cef_display_handler_t *self, cef_browser_t *b, double prog) {
    push_ev(((SurfCefDisplayHandler *)self)->slot, ENGINE_EV_PROGRESS, 0, 0, (int32_t)(prog * 100.0), NULL, NULL);
    cef_release(b);
}

static int CEF_CALLBACK dsp_cursor(cef_display_handler_t *self, cef_browser_t *b,
                                   cef_cursor_handle_t cur, cef_cursor_type_t t,
                                   const cef_cursor_info_t *info) {
    static const struct { cef_cursor_type_t t; const char *n; } map[] = {
        { CT_HAND, "pointer" }, { CT_IBEAM, "text" }, { CT_CROSS, "crosshair" },
        { CT_WAIT, "wait" }, { CT_PROGRESS, "progress" }, { CT_GRAB, "grab" },
        { CT_GRABBING, "grabbing" }, { CT_MOVE, "move" }, { CT_NOTALLOWED, "not-allowed" },
        { CT_EASTWESTRESIZE, "ew-resize" }, { CT_NORTHSOUTHRESIZE, "ns-resize" }
    };
    const char *nm = "default";
    size_t i;
    (void)cur; (void)info;
    for (i = 0; i < sizeof(map) / sizeof(map[0]); ++i) if (map[i].t == t) { nm = map[i].n; break; }
    push_ev(((SurfCefDisplayHandler *)self)->slot, ENGINE_EV_CURSOR_CHANGED, 0, 0, 0, nm, NULL);
    cef_release(b);
    return 1;
}

/* Content-filter domain matching */

static size_t extract_host(const char *url, char *out, size_t cap) {
    const char *p = url ? strstr(url, "://") : NULL;
    size_t n = 0;
    if (!p) { out[0] = '\0'; return 0; }
    for (p += 3; *p && *p != '/' && *p != ':' && *p != '?' && *p != '#' && n + 1 < cap; ++p)
        out[n++] = (char)tolower((unsigned char)*p);
    out[n] = '\0';
    return n;
}

static cef_return_value_t CEF_CALLBACK rrh_before_load(cef_resource_request_handler_t *self,
    cef_browser_t *b, cef_frame_t *f, cef_request_t *req, cef_callback_t *cb) {
    CefViewSlot *s = ((SurfCefResourceRequestHandler *)self)->slot;
    cef_return_value_t rv = RV_CONTINUE;
    if (s && !s->destroyed && req && req->get_resource_type(req) != RT_MAIN_FRAME) {
        char *u = cef_userfree_to_cstr(req->get_url(req));
        char *fp = cef_userfree_to_cstr(req->get_first_party_for_cookies(req));
        char host[256], fhost[256];
        size_t hlen = extract_host(u, host, sizeof(host)), i;
        extract_host(fp, fhost, sizeof(fhost));
        if (hlen > 0 && strcmp(host, fhost) != 0) {
            pthread_mutex_lock(&s->filter_mu);
            for (i = 0; i < s->n_blocked; ++i) {
                const char *d = s->blocked_domains[i];
                size_t dl = strlen(d);
                if ((hlen == dl && strcmp(host, d) == 0) ||
                    (hlen > dl && host[hlen - dl - 1] == '.' && strcmp(host + hlen - dl, d) == 0)) {
                    rv = RV_CANCEL; break;
                }
            }
            pthread_mutex_unlock(&s->filter_mu);
        }
        free(u); free(fp);
    }
    cef_release(b); cef_release(f); cef_release(req); cef_release(cb);
    return rv;
}

static cef_resource_request_handler_t *CEF_CALLBACK req_get_rrh(cef_request_handler_t *self,
    cef_browser_t *b, cef_frame_t *f, cef_request_t *req, int nav, int dl,
    const cef_string_t *init, int *dis) {
    SurfCefRequestHandler *rh = (SurfCefRequestHandler *)self;
    (void)nav;(void)dl;(void)init;(void)dis;
    cef_release(b); cef_release(f); cef_release(req);
    if (!rh->rr) return NULL;
    cef_add_ref(rh->rr);
    return &rh->rr->cef;
}

static void CEF_CALLBACK req_term(cef_request_handler_t *self, cef_browser_t *b,
                                  cef_termination_status_t st, int code, const cef_string_t *e) {
    (void)code; (void)e;
    push_ev(((SurfCefRequestHandler *)self)->slot, ENGINE_EV_WEB_PROC_TERMINATED,
            (st == TS_PROCESS_OOM) ? ENGINE_TERM_EXCEEDED_MEMORY : ENGINE_TERM_CRASHED, 0, 0, NULL, NULL);
    cef_release(b);
}

/* Client dispatchers and factory */

static cef_render_handler_t *CEF_CALLBACK cli_rnd(cef_client_t *s) { SurfCefClient *c = (SurfCefClient *)s; cef_add_ref(c->render); return &c->render->cef; }
static cef_life_span_handler_t *CEF_CALLBACK cli_lsp(cef_client_t *s) { SurfCefClient *c = (SurfCefClient *)s; cef_add_ref(c->lifespan); return &c->lifespan->cef; }
static cef_load_handler_t *CEF_CALLBACK cli_lod(cef_client_t *s) { SurfCefClient *c = (SurfCefClient *)s; cef_add_ref(c->load); return &c->load->cef; }
static cef_display_handler_t *CEF_CALLBACK cli_dsp(cef_client_t *s) { SurfCefClient *c = (SurfCefClient *)s; cef_add_ref(c->display); return &c->display->cef; }
static cef_request_handler_t *CEF_CALLBACK cli_req(cef_client_t *s) { SurfCefClient *c = (SurfCefClient *)s; cef_add_ref(c->request); return &c->request->cef; }

#define NEW_SUB(dst, T, ct, p, sl) do { \
    (dst) = (T *)calloc(1, sizeof(T)); CEF_INIT_BASE((dst), ct, p); (dst)->slot = (sl); \
} while (0)

cef_client_t *cef_client_create(CefViewSlot *slot) {
    SurfCefClient *c = (SurfCefClient *)calloc(1, sizeof(*c));
    if (!c) return NULL;
    CEF_INIT_BASE(c, cef_client_t, cli);
    c->slot = slot;

    NEW_SUB(c->render, SurfCefRenderHandler, cef_render_handler_t, rnd, slot);
    c->render->cef.get_view_rect = rnd_view_rect; c->render->cef.get_screen_point = rnd_screen_pt;
    c->render->cef.get_screen_info = rnd_screen_info; c->render->cef.on_paint = rnd_on_paint;

    NEW_SUB(c->lifespan, SurfCefLifeSpanHandler, cef_life_span_handler_t, lsp, slot);
    c->lifespan->cef.on_before_popup = lsp_before_popup; c->lifespan->cef.on_after_created = lsp_after_created;
    c->lifespan->cef.do_close = lsp_do_close; c->lifespan->cef.on_before_close = lsp_before_close;

    NEW_SUB(c->load, SurfCefLoadHandler, cef_load_handler_t, lod, slot);
    c->load->cef.on_load_start = lod_start; c->load->cef.on_load_end = lod_end;

    NEW_SUB(c->display, SurfCefDisplayHandler, cef_display_handler_t, dsp, slot);
    c->display->cef.on_address_change = dsp_address; c->display->cef.on_title_change = dsp_title;
    c->display->cef.on_status_message = dsp_status; c->display->cef.on_loading_progress_change = dsp_progress;
    c->display->cef.on_cursor_change = dsp_cursor;

    NEW_SUB(c->rr, SurfCefResourceRequestHandler, cef_resource_request_handler_t, rrh, slot);
    c->rr->cef.on_before_resource_load = rrh_before_load;

    NEW_SUB(c->request, SurfCefRequestHandler, cef_request_handler_t, req, slot);
    c->request->rr = c->rr; cef_add_ref(c->rr);
    c->request->cef.get_resource_request_handler = req_get_rrh;
    c->request->cef.on_render_process_terminated = req_term;

    c->cef.get_render_handler = cli_rnd; c->cef.get_life_span_handler = cli_lsp;
    c->cef.get_load_handler = cli_lod; c->cef.get_display_handler = cli_dsp;
    c->cef.get_request_handler = cli_req; return &c->cef;
}

void cef_client_detach_slot(cef_client_t *client) {
    SurfCefClient *c = (SurfCefClient *)client;
    if (!c) return;
    c->slot = NULL;
    if (c->render) { c->render->slot = NULL; }
    if (c->lifespan) { c->lifespan->slot = NULL; }
    if (c->load) { c->load->slot = NULL; }
    if (c->display) { c->display->slot = NULL; }
    if (c->request) { c->request->slot = NULL; }
    if (c->rr) { c->rr->slot = NULL; }
}
