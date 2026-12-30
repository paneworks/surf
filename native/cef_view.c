#include "cef_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <sys/stat.h>

static uint64_t fnv1a64(const char *s) {
    uint64_t h = 14695981039346656037ULL;
    for (; s && *s; ++s) { h ^= (unsigned char)*s; h *= 1099511628211ULL; }
    return h;
}

static cef_browser_host_t *slot_host(CefViewSlot *s) {
    return (s && s->browser) ? s->browser->get_host(s->browser) : NULL;
}

static int grow_arr(void **ptr, size_t *cap, size_t n, size_t elem) {
    if (n < *cap) return 1;
    size_t nc = *cap ? (*cap * 2u) : 16u;
    void *nb = realloc(*ptr, nc * elem);
    if (!nb) return 0;
    *ptr = nb; *cap = nc;
    return 1;
}

static uint32_t cef_map_mods(uint32_t mods) {
    uint32_t o = EVENTFLAG_NONE;
    if (mods & (1u << 0)) o |= EVENTFLAG_SHIFT_DOWN;
    if (mods & (1u << 2)) o |= EVENTFLAG_CONTROL_DOWN;
    if (mods & (1u << 3)) o |= EVENTFLAG_ALT_DOWN;
    if (mods & (1u << 6)) o |= EVENTFLAG_COMMAND_DOWN;
    return o;
}

/* View lifecycle */

uint64_t impl_cef_view_create(EngineRuntime *rt, uint32_t ephemeral,
                              const char *cache_dir, const char *cookie_file,
                              int32_t width, int32_t height, double scale) {
    CefViewSlot *s;
    cef_window_info_t wi = {0};
    cef_browser_settings_t bs = {0};
    cef_request_context_t *rctx = NULL;
    cef_string_t url;
    (void)cookie_file;
    if (!rt || rt->n_views >= CEF_MAX_VIEWS || !(s = (CefViewSlot *)calloc(1, sizeof(*s)))) return 0;

    s->id = rt->next_id++; s->rt = rt;
    s->width = (width > 0) ? width : 800; s->height = (height > 0) ? height : 600;
    s->scale = (scale > 0.0) ? scale : 1.0; s->zoom_level = 1.0; s->bg_rgba = 0xFFFFFFFFu;
    pthread_mutex_init(&s->frame_mu, NULL); pthread_mutex_init(&s->filter_mu, NULL);
    if (!(s->client = cef_client_create(s))) {
        pthread_mutex_destroy(&s->frame_mu); pthread_mutex_destroy(&s->filter_mu);
        free(s); return 0;
    }
    rt->views[rt->n_views++] = s;

    if (ephemeral || (cache_dir && cache_dir[0])) {
        cef_request_context_settings_t rcs = {0};
        char cpath[600];
        rcs.size = sizeof(rcs);
        if (!ephemeral && cache_dir && cache_dir[0]) {
            const char *sep = strchr(cache_dir, '|'), *src = (sep && sep[1]) ? (sep + 1) : cache_dir;
            snprintf(cpath, sizeof(cpath), "%s/ctx_%016llx", rt->root_cache_dir, (unsigned long long)fnv1a64(src));
            mkdir(cpath, 0700); cef_cstr_set(&rcs.cache_path, cpath);
        }
        rctx = cef_request_context_create_context(&rcs, NULL);
        cef_string_clear(&rcs.cache_path);
    }

    wi.size = sizeof(wi); wi.windowless_rendering_enabled = 1;
    wi.runtime_style = CEF_RUNTIME_STYLE_ALLOY;
    wi.bounds = (cef_rect_t){ 0, 0, s->width, s->height };
    bs.size = sizeof(bs); bs.windowless_frame_rate = 120;
    bs.background_color = rt->bg_argb ? rt->bg_argb : (rt->dark_mode ? 0xFF111318u : 0xFFFFFFFFu);
    cef_cstr_set(&url, "about:blank");
    cef_add_ref(s->client);
    cef_browser_host_create_browser(&wi, s->client, &url, &bs, NULL, rctx);
    cef_string_clear(&url);
    return s->id;
}

void impl_cef_view_resize(EngineRuntime *rt, uint64_t vid,
                          int32_t width, int32_t height, double scale) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    cef_browser_host_t *host;
    if (!s || width <= 0 || height <= 0) return;
    s->width = width; s->height = height;
    if (scale > 0.0) s->scale = scale;
    if ((host = slot_host(s)) != NULL) {
        host->notify_screen_info_changed(host); host->was_resized(host); cef_release(host);
    }
}

void impl_cef_view_set_focus(EngineRuntime *rt, uint64_t vid, uint32_t focused) {
    cef_browser_host_t *host = slot_host(cef_rt_find_view(rt, vid));
    if (host) { host->set_focus(host, focused ? 1 : 0); cef_release(host); }
}

void impl_cef_view_destroy(EngineRuntime *rt, uint64_t vid) {
    CefViewSlot *s = NULL;
    cef_browser_host_t *host;
    size_t i;
    if (!rt || vid == 0) return;
    for (i = 0; i < rt->n_views; ++i) {
        if (rt->views[i] && rt->views[i]->id == vid) {
            s = rt->views[i]; rt->views[i] = rt->views[--rt->n_views]; rt->views[rt->n_views] = NULL;
            break;
        }
    }
    if (!s) return;
    s->closing = s->destroyed = 1;
    cef_client_detach_slot(s->client);
    if ((host = slot_host(s)) != NULL) { host->close_browser(host, 1); cef_release(host); }
    cef_release(s->browser); cef_release(s->client);
    for (i = 0; i < s->n_scripts; ++i) free(s->scripts[i].code);
    for (i = 0; i < s->n_styles; ++i) free(s->styles[i]);
    for (i = 0; i < s->n_blocked; ++i) free(s->blocked_domains[i]);
    free(s->scripts); free(s->styles); free(s->blocked_domains);
    free(s->shm_buf); free(s->pending_uri); free(s->cur_uri); free(s->find_text);
    pthread_mutex_destroy(&s->frame_mu); pthread_mutex_destroy(&s->filter_mu);
    free(s);
}

uint64_t impl_cef_view_page_id(EngineRuntime *rt, uint64_t vid) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    if (!s) return 0;
    return s->browser ? (uint64_t)s->browser->get_identifier(s->browser) : s->id;
}

/* Input translation */

static int xkb_to_vk(uint32_t sym, char16_t *ch) {
    static const struct { uint32_t sym; uint16_t vk; uint16_t ch; } ktab[] = {
        {0xFF08u,0x08,0},{0xFF09u,0x09,'\t'},{0xFF0Du,0x0D,'\r'},{0xFF8Du,0x0D,'\r'},
        {0xFF1Bu,0x1B,0},{0xFF50u,0x24,0},{0xFF51u,0x25,0},{0xFF52u,0x26,0},{0xFF53u,0x27,0},
        {0xFF54u,0x28,0},{0xFF55u,0x21,0},{0xFF56u,0x22,0},{0xFF57u,0x23,0},{0xFF63u,0x2D,0},
        {0xFFFFu,0x2E,0},{0xFFE1u,0x10,0},{0xFFE2u,0x10,0},{0xFFE3u,0x11,0},{0xFFE4u,0x11,0},
        {0xFFE9u,0x12,0},{0xFFEAu,0x12,0}
    };
    static const char *oem_k = ";:=+,-./`~[{\\|]}'\"";
    static const uint8_t oem_v[] = {0xBA,0xBB,0xBC,0xBD,0xBE,0xBF,0xC0,0xDB,0xDC,0xDD,0xDE};
    size_t i;
    *ch = 0;
    if (sym >= 0x20u && sym <= 0x7Eu) {
        const char *p;
        *ch = (char16_t)sym;
        if (sym >= 'a' && sym <= 'z') return (int)(sym - 'a' + 'A');
        if ((sym >= 'A' && sym <= 'Z') || (sym >= '0' && sym <= '9') || sym == ' ') return (int)sym;
        if ((p = strchr(oem_k, (int)sym)) != NULL) return oem_v[(size_t)(p - oem_k) / 2u];
        return 0;
    }
    if (sym >= 0x01000000u && sym <= 0x0110FFFFu) { *ch = (char16_t)(sym & 0xFFFFu); return 0; }
    if (sym >= 0xFFBEu && sym <= 0xFFC9u) return (int)(0x70u + sym - 0xFFBEu);
    if (sym >= 0xFFB0u && sym <= 0xFFB9u) { *ch = (char16_t)('0' + sym - 0xFFB0u); return (int)(0x60u + sym - 0xFFB0u); }
    for (i = 0; i < sizeof(ktab) / sizeof(ktab[0]); ++i)
        if (ktab[i].sym == sym) { *ch = ktab[i].ch; return ktab[i].vk; }
    return 0;
}

void impl_cef_input_key(EngineRuntime *rt, uint64_t vid, uint32_t pressed,
                        uint32_t time_ms, uint32_t mods, uint32_t keycode, uint32_t keyval) {
    cef_browser_host_t *host = slot_host(cef_rt_find_view(rt, vid));
    cef_key_event_t ev;
    char16_t ch = 0;
    (void)time_ms;
    if (!host) return;
    memset(&ev, 0, sizeof(ev));
    ev.size = sizeof(ev);
    ev.modifiers = cef_map_mods(mods);
    ev.windows_key_code = xkb_to_vk(keyval, &ch);
    ev.native_key_code = (int)keycode;
    ev.character = ev.unmodified_character = ch;
    if (pressed) {
        ev.type = KEYEVENT_RAWKEYDOWN;
        host->send_key_event(host, &ev);
        if (ch != 0 && !(mods & ((1u << 2) | (1u << 3) | (1u << 6)))) {
            ev.type = KEYEVENT_CHAR; ev.windows_key_code = (int)ch;
            host->send_key_event(host, &ev);
        }
    } else { ev.type = KEYEVENT_KEYUP; host->send_key_event(host, &ev); }
    cef_release(host);
}

void impl_cef_input_pointer_move(EngineRuntime *rt, uint64_t vid, uint32_t time_ms,
                                 uint32_t mods, double x, double y) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    cef_browser_host_t *host = slot_host(s);
    cef_mouse_event_t me = { (int)lrint(x), (int)lrint(y), cef_map_mods(mods) };
    (void)time_ms;
    if (!host) return;
    s->last_x = x; s->last_y = y;
    host->send_mouse_move_event(host, &me, 0);
    cef_release(host);
}

void impl_cef_input_pointer_button(EngineRuntime *rt, uint64_t vid, uint32_t pressed,
                                   uint32_t time_ms, uint32_t mods, uint32_t button,
                                   double x, double y) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    cef_browser_host_t *host = slot_host(s);
    cef_mouse_event_t me = { (int)lrint(x), (int)lrint(y), cef_map_mods(mods) };
    cef_mouse_button_type_t mbt = (button == 2u) ? MBT_MIDDLE : ((button == 3u) ? MBT_RIGHT : MBT_LEFT);
    if (!host) return;
    if (pressed) {
        if (s->click_btn == button && (time_ms - s->click_time_ms) < 400u &&
            fabs(x - s->last_x) < 6.0 && fabs(y - s->last_y) < 6.0)
            s->click_count = (s->click_count % 3) + 1;
        else s->click_count = 1;
        s->click_btn = button; s->click_time_ms = time_ms;
    }
    s->last_x = x; s->last_y = y;
    host->send_mouse_click_event(host, &me, mbt, !pressed, s->click_count > 0 ? s->click_count : 1);
    cef_release(host);
}

void impl_cef_input_pointer_leave(EngineRuntime *rt, uint64_t vid, uint32_t time_ms,
                                  double x, double y) {
    cef_browser_host_t *host = slot_host(cef_rt_find_view(rt, vid));
    cef_mouse_event_t me = { (int)lrint(x), (int)lrint(y), EVENTFLAG_NONE };
    (void)time_ms;
    if (host) { host->send_mouse_move_event(host, &me, 1); cef_release(host); }
}

void impl_cef_input_scroll(EngineRuntime *rt, uint64_t vid, uint32_t time_ms,
                           uint32_t mods, double dx, double dy, uint32_t precise,
                           double x, double y) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    cef_browser_host_t *host = slot_host(s);
    cef_mouse_event_t me = { (int)lrint(x), (int)lrint(y), cef_map_mods(mods) };
    int ix, iy;
    (void)time_ms;
    if (!host) return;
    if (precise) {
        if ((s->scroll_rem_x * (-dx)) < 0.0) s->scroll_rem_x = 0.0;
        if ((s->scroll_rem_y * (-dy)) < 0.0) s->scroll_rem_y = 0.0;
        s->scroll_rem_x -= dx;
        s->scroll_rem_y -= dy;
        ix = (int)trunc(s->scroll_rem_x);
        iy = (int)trunc(s->scroll_rem_y);
        s->scroll_rem_x -= (double)ix;
        s->scroll_rem_y -= (double)iy;
        if (ix == 0 && iy == 0) { cef_release(host); return; }
    } else {
        s->scroll_rem_x = 0.0;
        s->scroll_rem_y = 0.0;
        ix = (int)lrint(-dx * 100.0);
        iy = (int)lrint(-dy * 100.0);
        if (ix == 0 && dx != 0.0) ix = (dx > 0.0) ? -1 : 1;
        if (iy == 0 && dy != 0.0) iy = (dy > 0.0) ? -1 : 1;
    }
    host->send_mouse_wheel_event(host, &me, ix, iy);
    cef_release(host);
}

/* SHM frame handoff */

uint32_t impl_cef_frame_acquire(EngineRuntime *rt, uint64_t vid, EngineFrame *out) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    if (!s || !out) return 0;
    pthread_mutex_lock(&s->frame_mu);
    if (!s->shm_buf || !s->frame_dirty || s->shm_w == 0 || s->shm_h == 0) {
        pthread_mutex_unlock(&s->frame_mu); return 0;
    }
    memset(out, 0, sizeof(*out));
    out->kind = ENGINE_FRAME_SHM; out->width = s->shm_w; out->height = s->shm_h;
    out->format = CEF_DRM_FORMAT_ARGB8888; out->stride = s->shm_w * 4u;
    out->n_planes = 1u; out->fd = -1; out->frame_id = s->frame_seq; out->buf_id = 0;
    s->frame_dirty = 0;
    pthread_mutex_unlock(&s->frame_mu);
    return 1u;
}

uint32_t impl_cef_frame_copy_shm(EngineRuntime *rt, uint64_t vid, uint8_t *dst, size_t dst_len) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    size_t avail, n;
    if (!s || !dst || dst_len == 0) return 0;
    pthread_mutex_lock(&s->frame_mu);
    avail = (size_t)s->shm_w * (size_t)s->shm_h * 4u;
    n = (s->shm_buf && avail > 0) ? ((avail < dst_len) ? avail : dst_len) : 0;
    if (n > 0) memcpy(dst, s->shm_buf, n);
    pthread_mutex_unlock(&s->frame_mu);
    return (uint32_t)n;
}

void impl_cef_frame_release(EngineRuntime *rt, uint64_t vid, uint64_t fid)
{ (void)rt; (void)vid; (void)fid; }

/* Navigation, scripts, styles, find, and content filters */

void impl_cef_view_load_uri(EngineRuntime *rt, uint64_t vid, const char *uri) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    if (!s || !uri || !uri[0]) return;
    if (s->browser) {
        cef_frame_t *mf = s->browser->get_main_frame(s->browser);
        if (mf) { cef_string_t u; cef_cstr_set(&u, uri); mf->load_url(mf, &u); cef_string_clear(&u); cef_release(mf); }
    } else { free(s->pending_uri); s->pending_uri = strdup(uri); }
}
void impl_cef_view_load_alternate_html(EngineRuntime *rt, uint64_t vid,
                                       const char *html, const char *curi) {
    static const char hx[] = "0123456789ABCDEF";
    size_t len = html ? strlen(html) : 0, i;
    char *uri = (char *)malloc(len * 3u + 32u), *p;
    (void)curi;
    if (!uri) return;
    memcpy(uri, "data:text/html;charset=utf-8,", 29u); p = uri + 29u;
    for (i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)html[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') *p++ = (char)c;
        else { *p++ = '%'; *p++ = hx[c >> 4]; *p++ = hx[c & 15]; }
    }
    *p = '\0'; impl_cef_view_load_uri(rt, vid, uri); free(uri);
}
const char *impl_cef_view_get_uri(EngineRuntime *rt, uint64_t vid) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    if (!s) return "";
    cef_frame_t *mf = s->browser ? s->browser->get_main_frame(s->browser) : NULL;
    if (mf) { free(s->cur_uri); s->cur_uri = cef_userfree_to_cstr(mf->get_url(mf)); cef_release(mf); }
    return s->cur_uri ? s->cur_uri : "";
}
void impl_cef_view_reload(EngineRuntime *rt, uint64_t vid, uint32_t bypass) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    if (s && s->browser) { if (bypass) s->browser->reload_ignore_cache(s->browser); else s->browser->reload(s->browser); }
}
void impl_cef_view_stop_loading(EngineRuntime *rt, uint64_t vid) { CefViewSlot *s = cef_rt_find_view(rt, vid); if (s && s->browser) s->browser->stop_load(s->browser); }
void impl_cef_view_go_back(EngineRuntime *rt, uint64_t vid) { CefViewSlot *s = cef_rt_find_view(rt, vid); if (s && s->browser) s->browser->go_back(s->browser); }
void impl_cef_view_go_forward(EngineRuntime *rt, uint64_t vid) { CefViewSlot *s = cef_rt_find_view(rt, vid); if (s && s->browser) s->browser->go_forward(s->browser); }
void impl_cef_view_set_zoom(EngineRuntime *rt, uint64_t vid, double level) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    cef_browser_host_t *host = slot_host(s);
    if (!s) return;
    s->zoom_level = (level < 0.1) ? 0.1 : level;
    if (host) { host->set_zoom_level(host, log(s->zoom_level) / log(1.2)); cef_release(host); }
}
double impl_cef_view_get_zoom(EngineRuntime *rt, uint64_t vid) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    cef_browser_host_t *host = slot_host(s);
    if (!s) return 1.0;
    if (host) { double z = host->get_zoom_level(host); cef_release(host); return pow(1.2, z); }
    return s->zoom_level;
}
void impl_cef_view_eval_js(EngineRuntime *rt, uint64_t vid, const char *script, uint32_t iso) {
    CefViewSlot *s = cef_rt_find_view(rt, vid); (void)iso;
    cef_frame_t *mf = (s && s->browser) ? s->browser->get_main_frame(s->browser) : NULL;
    if (mf) { cef_exec_js(mf, script, "surf://eval"); cef_release(mf); }
}

void impl_cef_view_set_background_color(EngineRuntime *rt, uint64_t vid, uint32_t rgba) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    if (rt) rt->bg_argb = ((rgba & 0xFFu) << 24) | (rgba >> 8);
    if (s) s->bg_rgba = rgba;
}
void impl_cef_view_clear_scripts(EngineRuntime *rt, uint64_t vid) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    if (!s) return;
    for (size_t i = 0; i < s->n_scripts; ++i) free(s->scripts[i].code);
    s->n_scripts = 0;
}
void impl_cef_view_add_user_script(EngineRuntime *rt, uint64_t vid, const char *script,
                                   uint32_t at_start, uint32_t all_frames, uint32_t iso) {
    CefViewSlot *s = cef_rt_find_view(rt, vid); (void)iso;
    if (!s || !script || !script[0]) return;
    if (!grow_arr((void **)&s->scripts, &s->cap_scripts, s->n_scripts, sizeof(*s->scripts))) return;
    s->scripts[s->n_scripts++] = (CefUserScript){ strdup(script), at_start ? 1u : 0u, all_frames ? 1u : 0u };
}
static void reapply_styles(CefViewSlot *s) {
    cef_frame_t *mf = (s && s->browser) ? s->browser->get_main_frame(s->browser) : NULL;
    if (mf) { cef_slot_inject_styles(s, mf); cef_release(mf); }
}
void impl_cef_view_clear_styles(EngineRuntime *rt, uint64_t vid) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    if (!s) return;
    for (size_t i = 0; i < s->n_styles; ++i) free(s->styles[i]);
    s->n_styles = 0; reapply_styles(s);
}
void impl_cef_view_add_style(EngineRuntime *rt, uint64_t vid, const char *css) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    if (!s || !css || !css[0]) return;
    if (!grow_arr((void **)&s->styles, &s->cap_styles, s->n_styles, sizeof(*s->styles))) return;
    s->styles[s->n_styles++] = strdup(css); reapply_styles(s);
}
static void do_find(CefViewSlot *s, int fwd, int next) {
    cef_browser_host_t *host = slot_host(s);
    cef_string_t q;
    if (!host || !s->find_text || !s->find_text[0]) { cef_release(host); return; }
    cef_cstr_set(&q, s->find_text);
    host->find(host, &q, fwd, !(s->find_opts & ENGINE_FIND_CASE_INSENSITIVE), next);
    cef_string_clear(&q); cef_release(host);
}
void impl_cef_view_find_search(EngineRuntime *rt, uint64_t vid, const char *t, uint32_t opts) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    if (!s) return;
    free(s->find_text); s->find_text = t ? strdup(t) : NULL; s->find_opts = opts; do_find(s, 1, 0);
}
void impl_cef_view_find_next(EngineRuntime *rt, uint64_t vid) { do_find(cef_rt_find_view(rt, vid), 1, 1); }
void impl_cef_view_find_prev(EngineRuntime *rt, uint64_t vid) { do_find(cef_rt_find_view(rt, vid), 0, 1); }
void impl_cef_view_find_finish(EngineRuntime *rt, uint64_t vid) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    cef_browser_host_t *host = slot_host(s);
    if (s) { free(s->find_text); s->find_text = NULL; }
    if (host) { host->stop_finding(host, 1); cef_release(host); }
}
const char *impl_cef_view_find_text(EngineRuntime *rt, uint64_t vid)
{ CefViewSlot *s = cef_rt_find_view(rt, vid); return (s && s->find_text) ? s->find_text : ""; }
void impl_cef_view_toggle_inspector(EngineRuntime *rt, uint64_t vid, uint32_t allowed) {
    cef_browser_host_t *host = allowed ? slot_host(cef_rt_find_view(rt, vid)) : NULL;
    if (host) { if (host->has_dev_tools(host)) host->close_dev_tools(host); cef_release(host); }
}

static void add_blocked_domain(CefViewSlot *s, const char *dom, size_t len) {
    char buf[256];
    if (len < 4 || len >= sizeof(buf)) return;
    for (size_t i = 0; i < len; ++i) buf[i] = (char)tolower((unsigned char)dom[i]);
    buf[len] = '\0';
    if (!strchr(buf, '.') || buf[0] == '.' || buf[len - 1] == '.') return;
    if (grow_arr((void **)&s->blocked_domains, &s->cap_blocked, s->n_blocked, sizeof(char *)))
        s->blocked_domains[s->n_blocked++] = strdup(buf);
}
void impl_cef_view_clear_content_filters(EngineRuntime *rt, uint64_t vid) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    if (!s) return;
    pthread_mutex_lock(&s->filter_mu);
    for (size_t i = 0; i < s->n_blocked; ++i) free(s->blocked_domains[i]);
    s->n_blocked = 0;
    pthread_mutex_unlock(&s->filter_mu);
}

void impl_cef_view_set_content_filter(EngineRuntime *rt, uint64_t vid,
                                      const char *store_dir, const char *filter_id,
                                      const char *rules_json) {
    CefViewSlot *s = cef_rt_find_view(rt, vid);
    const char *p = rules_json;
    (void)store_dir; (void)filter_id;
    if (!s || !rules_json || !rules_json[0]) return;
    pthread_mutex_lock(&s->filter_mu);
    while ((p = strstr(p, "\"url-filter\"")) != NULL) {
        char tok[256]; size_t tlen = 0;
        p = strchr(p + 12, ':');
        if (!p || !(p = strchr(p, '"'))) break;
        for (++p; *p && *p != '"'; ++p) {
            char c = *p;
            if (c == '\\' && p[1]) {
                ++p;
                if (*p == '\\' && p[1] == '.') { ++p; c = '.'; }
                else if (*p == '.') { c = '.'; }
                else { if (tlen) { add_blocked_domain(s, tok, tlen); tlen = 0; } continue; }
            }
            if (isalnum((unsigned char)c) || c == '-' || c == '.') {
                if (tlen + 1 < sizeof(tok)) tok[tlen++] = c;
            } else if (tlen) { add_blocked_domain(s, tok, tlen); tlen = 0; }
        }
        if (tlen) add_blocked_domain(s, tok, tlen);
    }
    pthread_mutex_unlock(&s->filter_mu);
}
