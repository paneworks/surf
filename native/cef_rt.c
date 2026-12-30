#include "cef_internal.h"

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_cef_anchor = 0;

/* String conversion and event queue */

void cef_cstr_set(cef_string_t *dst, const char *src) {
    memset(dst, 0, sizeof(*dst));
    if (src && src[0])
        cef_string_from_utf8(src, strlen(src), dst);
}

char *cef_str_to_cstr(const cef_string_t *src) {
    cef_string_utf8_t u8;
    char *out;
    if (!src || !src->str || src->length == 0)
        return strdup("");
    memset(&u8, 0, sizeof(u8));
    cef_string_to_utf8(src->str, src->length, &u8);
    out = u8.str ? strndup(u8.str, u8.length) : strdup("");
    cef_string_utf8_clear(&u8);
    return out;
}

char *cef_userfree_to_cstr(cef_string_userfree_t src) {
    char *out = cef_str_to_cstr(src);
    if (src) cef_string_userfree_free(src);
    return out;
}

void cef_exec_js(cef_frame_t *frame, const char *code, const char *url) {
    cef_string_t sc, su;
    if (!frame || !code || !code[0]) return;
    cef_cstr_set(&sc, code);
    cef_cstr_set(&su, url ? url : "surf://js");
    frame->execute_java_script(frame, &sc, &su, 0);
    cef_string_clear(&sc);
    cef_string_clear(&su);
}

void cef_rt_wakeup(EngineRuntime *rt) {
    uint8_t b = 1;
    if (rt && rt->wakeup_pipe[1] >= 0 && write(rt->wakeup_pipe[1], &b, 1) < 0)
        (void)errno;
}

static void drain_wakeup(EngineRuntime *rt) {
    uint8_t buf[64];
    if (rt && rt->wakeup_pipe[0] >= 0) while (read(rt->wakeup_pipe[0], buf, sizeof(buf)) > 0) {}
}

void cef_rt_push_event(EngineRuntime *rt, const EngineEvent *ev,
                       const char *s0, const char *s1) {
    uint32_t idx;
    if (!rt || !ev)
        return;
    pthread_mutex_lock(&rt->ev_mu);
    if (rt->ev_count >= CEF_EV_CAP) {
        free(rt->ring[rt->ev_head].str0);
        free(rt->ring[rt->ev_head].str1);
        rt->ring[rt->ev_head].str0 = NULL;
        rt->ring[rt->ev_head].str1 = NULL;
        rt->ev_head = (rt->ev_head + 1u) % CEF_EV_CAP;
        rt->ev_count--;
    }
    idx = (rt->ev_head + rt->ev_count) % CEF_EV_CAP;
    rt->ring[idx].ev = *ev;
    rt->ring[idx].str0 = s0 ? strdup(s0) : NULL;
    rt->ring[idx].str1 = s1 ? strdup(s1) : NULL;
    rt->ev_count++;
    pthread_mutex_unlock(&rt->ev_mu);
    cef_rt_wakeup(rt);
}

CefViewSlot *cef_rt_find_view(EngineRuntime *rt, uint64_t vid) {
    size_t i;
    if (!rt || vid == 0)
        return NULL;
    for (i = 0; i < rt->n_views; ++i)
        if (rt->views[i] && rt->views[i]->id == vid)
            return rt->views[i];
    return NULL;
}

/* Widevine CDM hint and path resolution */

static int resolve_plugin_dir(char *out, size_t cap) {
    Dl_info info;
    const char *slash;
    out[0] = '\0';
    if (!dladdr(&g_cef_anchor, &info) || !info.dli_fname || !info.dli_fname[0])
        return 0;
    slash = strrchr(info.dli_fname, '/');
    if (!slash)
        return 0;
    snprintf(out, cap, "%.*s", (int)(slash - info.dli_fname), info.dli_fname);
    return out[0] != '\0';
}

static void resolve_widevine_dir(char *out, size_t cap) {
    const char *wv = getenv("SURF_WIDEVINE_DIR");
    char pdir[512];
    out[0] = '\0';
    if (resolve_plugin_dir(pdir, sizeof(pdir))) {
        snprintf(out, cap, "%s/cef/WidevineCdm", pdir);
        if (access(out, R_OK) == 0) return;
        snprintf(out, cap, "%s/WidevineCdm", pdir);
        if (access(out, R_OK) == 0) return;
        out[0] = '\0';
    }
    if (wv && wv[0] && access(wv, R_OK) == 0)
        snprintf(out, cap, "%s", wv);
}

static void write_widevine_hint(const char *root_cache) {
    char wv[560];
    char dir_path[640], hint_path[700];
    FILE *fp;
    const char *p;
    resolve_widevine_dir(wv, sizeof(wv));
    if (!wv[0] || !root_cache || !root_cache[0])
        return;
    snprintf(dir_path, sizeof(dir_path), "%s/WidevineCdm", root_cache);
    mkdir(root_cache, 0700);
    mkdir(dir_path, 0700);
    snprintf(hint_path, sizeof(hint_path),
             "%s/latest-component-updated-widevine-cdm", dir_path);
    fp = fopen(hint_path, "wb");
    if (!fp)
        return;
    fputs("{\"Path\":\"", fp);
    for (p = wv; *p; ++p) {
        if (*p == '"' || *p == '\\')
            fputc('\\', fp);
        fputc(*p, fp);
    }
    fputs("\"}\n", fp);
    fclose(fp);
}

static void resolve_helper_path(char *out, size_t cap) {
    const char *edir = getenv("SURF_ENGINE_DIR");
    char pdir[512];
    out[0] = '\0';
    if (resolve_plugin_dir(pdir, sizeof(pdir))) {
        snprintf(out, cap, "%s/cef/surf-cef-helper", pdir);
        if (access(out, X_OK) == 0) return;
        snprintf(out, cap, "%s/surf-cef-helper", pdir);
        if (access(out, X_OK) == 0) return;
    }
    if (edir && edir[0]) {
        snprintf(out, cap, "%s/cef/surf-cef-helper", edir);
        if (access(out, X_OK) == 0) return;
        snprintf(out, cap, "%s/surf-cef-helper", edir);
        if (access(out, X_OK) == 0) return;
    }
}

static void resolve_cef_paths(char *res_out, size_t rcap, char *loc_out, size_t lcap) {
    const char *env = getenv("SURF_CEF_DIR");
    char pdir[512], probe[600];
    Dl_info info;
    res_out[0] = '\0';
    loc_out[0] = '\0';
    if (resolve_plugin_dir(pdir, sizeof(pdir))) {
        snprintf(probe, sizeof(probe), "%s/cef/locales", pdir);
        if (access(probe, R_OK) == 0) {
            snprintf(res_out, rcap, "%s/cef", pdir);
            snprintf(loc_out, lcap, "%s/cef/locales", pdir);
            return;
        }
        snprintf(probe, sizeof(probe), "%s/cef/Resources", pdir);
        if (access(probe, R_OK) == 0) {
            snprintf(res_out, rcap, "%s/cef/Resources", pdir);
            snprintf(loc_out, lcap, "%s/cef/Resources/locales", pdir);
            return;
        }
    }
    if (env && env[0]) {
        snprintf(res_out, rcap, "%s/Resources", env);
        snprintf(loc_out, lcap, "%s/Resources/locales", env);
        return;
    }
    if (dladdr((void *)cef_initialize, &info) && info.dli_fname) {
        const char *rel = strstr(info.dli_fname, "/Release/");
        if (rel) {
            snprintf(res_out, rcap, "%.*s/Resources", (int)(rel - info.dli_fname), info.dli_fname);
            snprintf(loc_out, lcap, "%.*s/Resources/locales", (int)(rel - info.dli_fname), info.dli_fname);
        }
    }
}

static void set_nonblock(int fd) {
    int fl = fcntl(fd, F_GETFL, 0);
    if (fl >= 0) fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    fcntl(fd, F_SETFD, FD_CLOEXEC);
}

/* Runtime lifecycle and poll step */

static EngineRuntime *impl_cef_rt_new(void) {
    EngineRuntime *rt;
    cef_main_args_t main_args;
    cef_settings_t settings;
    cef_app_t *app;
    const char *cache_env;
    char helper_path[512], res_path[560], loc_path[560];
    char *argv_stub[2] = { (char *)"surf", NULL };

    cef_api_hash(CEF_API_VERSION, 0);

    rt = (EngineRuntime *)calloc(1, sizeof(*rt));
    if (!rt)
        return NULL;
    rt->next_id = 1;
    rt->wakeup_pipe[0] = rt->wakeup_pipe[1] = -1;
    pthread_mutex_init(&rt->ev_mu, NULL);
    if (pipe(rt->wakeup_pipe) == 0) {
        set_nonblock(rt->wakeup_pipe[0]);
        set_nonblock(rt->wakeup_pipe[1]);
    }

    cache_env = getenv("SURF_CEF_CACHE_DIR");
    if (cache_env && cache_env[0]) {
        snprintf(rt->root_cache_dir, sizeof(rt->root_cache_dir), "%s", cache_env);
        mkdir(rt->root_cache_dir, 0700);
    } else {
        snprintf(rt->root_cache_dir, sizeof(rt->root_cache_dir), "/tmp/surf-cef-XXXXXX");
        if (!mkdtemp(rt->root_cache_dir))
            snprintf(rt->root_cache_dir, sizeof(rt->root_cache_dir),
                     "/tmp/surf-cef-%d", (int)getpid());
        mkdir(rt->root_cache_dir, 0700);
    }
    write_widevine_hint(rt->root_cache_dir);

    main_args.argc = 1;
    main_args.argv = argv_stub;
    memset(&settings, 0, sizeof(settings));
    settings.size = sizeof(cef_settings_t);
    settings.windowless_rendering_enabled = 1;
    settings.no_sandbox = 1;
    settings.multi_threaded_message_loop = 0;
    settings.external_message_pump = 0;
    settings.log_severity = LOGSEVERITY_WARNING;
    settings.disable_signal_handlers = 1;

    cef_cstr_set(&settings.root_cache_path, rt->root_cache_dir);
    resolve_helper_path(helper_path, sizeof(helper_path));
    if (helper_path[0])
        cef_cstr_set(&settings.browser_subprocess_path, helper_path);
    resolve_cef_paths(res_path, sizeof(res_path), loc_path, sizeof(loc_path));
    if (res_path[0]) {
        cef_cstr_set(&settings.resources_dir_path, res_path);
        cef_cstr_set(&settings.locales_dir_path, loc_path);
    }

    app = cef_app_create();
    rt->initialized = cef_initialize(&main_args, &settings, app, NULL);
    cef_string_clear(&settings.root_cache_path);
    cef_string_clear(&settings.browser_subprocess_path);
    cef_string_clear(&settings.resources_dir_path);
    cef_string_clear(&settings.locales_dir_path);

    if (!rt->initialized) {
        if (rt->wakeup_pipe[0] >= 0) close(rt->wakeup_pipe[0]);
        if (rt->wakeup_pipe[1] >= 0) close(rt->wakeup_pipe[1]);
        pthread_mutex_destroy(&rt->ev_mu);
        free(rt);
        return NULL;
    }
    return rt;
}

static void impl_cef_rt_free(EngineRuntime *rt) {
    uint32_t i;
    if (!rt) return;
    while (rt->n_views > 0) impl_cef_view_destroy(rt, rt->views[0]->id);
    if (rt->initialized) {
        for (i = 0; i < 4; ++i) cef_do_message_loop_work();
        cef_shutdown();
        rt->initialized = 0;
    }
    for (i = 0; i < CEF_EV_CAP; ++i) { free(rt->ring[i].str0); free(rt->ring[i].str1); }
    free(rt->cur_str0); free(rt->cur_str1);
    if (rt->wakeup_pipe[0] >= 0) close(rt->wakeup_pipe[0]);
    if (rt->wakeup_pipe[1] >= 0) close(rt->wakeup_pipe[1]);
    pthread_mutex_destroy(&rt->ev_mu);
    free(rt);
}

static const char *impl_cef_rt_name(EngineRuntime *rt) { (void)rt; return "cef"; }

static uint64_t impl_cef_poll_step(EngineRuntime *rt, const int32_t *extra_fds,
                                   size_t n_fds, int32_t timeout_ms) {
    struct pollfd pfds[CEF_MAX_EXT_FDS + 1];
    size_t n_ext = 0, i;
    int eff;
    uint32_t pending;
    uint64_t mask = 0;
    if (!rt)
        return 0;

    cef_do_message_loop_work();
    pthread_mutex_lock(&rt->ev_mu);
    pending = rt->ev_count;
    pthread_mutex_unlock(&rt->ev_mu);

    eff = pending ? 0 : ((timeout_ms < 0 || timeout_ms > 16) ? 16 : timeout_ms);
    if (extra_fds && n_fds > 0)
        n_ext = (n_fds > CEF_MAX_EXT_FDS) ? CEF_MAX_EXT_FDS : n_fds;

    pfds[0] = (struct pollfd){ rt->wakeup_pipe[0],
                               (rt->wakeup_pipe[0] >= 0) ? POLLIN : 0, 0 };
    for (i = 0; i < n_ext; ++i)
        pfds[1 + i] = (struct pollfd){ extra_fds[i],
                                       (extra_fds[i] >= 0) ? POLLIN : 0, 0 };

    if (poll(pfds, (nfds_t)(1 + n_ext), eff) > 0) {
        if (pfds[0].revents & POLLIN)
            drain_wakeup(rt);
        for (i = 0; i < n_ext; ++i)
            if (extra_fds[i] >= 0 && (pfds[1 + i].revents & (POLLIN | POLLERR | POLLHUP)))
                mask |= ((uint64_t)1u << (uint32_t)i);
    }
    cef_do_message_loop_work();
    return mask;
}

static uint32_t impl_cef_next_event(EngineRuntime *rt, EngineEvent *out_ev) {
    CefEventSlot *slot;
    if (!rt || !out_ev) return 0;
    pthread_mutex_lock(&rt->ev_mu);
    if (rt->ev_count == 0) { pthread_mutex_unlock(&rt->ev_mu); return 0; }
    slot = &rt->ring[rt->ev_head];
    *out_ev = slot->ev;
    free(rt->cur_str0); free(rt->cur_str1);
    rt->cur_str0 = slot->str0; rt->cur_str1 = slot->str1;
    slot->str0 = slot->str1 = NULL;
    rt->ev_head = (rt->ev_head + 1u) % CEF_EV_CAP;
    rt->ev_count--;
    pthread_mutex_unlock(&rt->ev_mu);
    return 1;
}

static const char *impl_cef_event_str0(EngineRuntime *rt) { return (rt && rt->cur_str0) ? rt->cur_str0 : ""; }
static const char *impl_cef_event_str1(EngineRuntime *rt) { return (rt && rt->cur_str1) ? rt->cur_str1 : ""; }

/* Settings, TLS, and policy stubs */

static void impl_cef_set_bool(EngineRuntime *r, uint64_t v, uint32_t i, uint32_t x) { (void)r;(void)v;(void)i;(void)x; }
static void impl_cef_set_int(EngineRuntime *r, uint64_t v, uint32_t i, int32_t x) { (void)r;(void)v;(void)i;(void)x; }
static void impl_cef_set_str(EngineRuntime *r, uint64_t v, uint32_t i, const char *x) { (void)r;(void)v;(void)i;(void)x; }
static void impl_cef_set_strl(EngineRuntime *r, uint64_t v, uint32_t i, const char *x) { (void)r;(void)v;(void)i;(void)x; }
static void impl_cef_set_dark(EngineRuntime *r, uint32_t e) { if (r) r->dark_mode = e ? 1u : 0u; }
static void impl_cef_set_cookie(EngineRuntime *r, uint64_t v, uint32_t p) { (void)r;(void)v;(void)p; }
static void impl_cef_set_tls(EngineRuntime *r, uint64_t v, uint32_t s) { (void)r;(void)v;(void)s; }
static void impl_cef_set_cache(EngineRuntime *r, uint64_t v, uint32_t d) { (void)r;(void)v;(void)d; }
static void impl_cef_set_proxy(EngineRuntime *r, uint64_t v, uint32_t m, const char *u, const char *i, const char *s)
{ (void)r;(void)v;(void)m;(void)u;(void)i;(void)s; }
static void impl_cef_set_itp(EngineRuntime *r, uint64_t v, uint32_t e) { (void)r;(void)v;(void)e; }
static uint32_t impl_cef_allow_cert(EngineRuntime *r, uint64_t v, const char *p, const char *h)
{ (void)r;(void)v;(void)p;(void)h; return 0; }
static uint32_t impl_cef_tls_info(EngineRuntime *r, uint64_t v, uint32_t *e) { (void)r;(void)v; if (e) *e = 0; return 0; }
static const char *impl_cef_tls_pem(EngineRuntime *r, uint64_t v) { (void)r;(void)v; return ""; }
static void impl_cef_clear_cert(EngineRuntime *r, uint64_t v) { (void)r;(void)v; }
static void impl_cef_policy_resp(EngineRuntime *r, uint64_t d, uint32_t u) { (void)r;(void)d;(void)u; }
static void impl_cef_perm_resp(EngineRuntime *r, uint64_t p, uint32_t a) { (void)r;(void)p;(void)a; }

static const char *impl_cef_set_ua(EngineRuntime *rt, uint64_t vid, const char *full,
                                   uint32_t append, const char *ver) {
    (void)vid;
    if (!rt) return "";
    if (full && full[0]) snprintf(rt->ua_buf, sizeof(rt->ua_buf), "%s", full);
    else if (append && ver && ver[0]) snprintf(rt->ua_buf, sizeof(rt->ua_buf), "Mozilla/5.0 Surf/%s", ver);
    else rt->ua_buf[0] = '\0';
    return rt->ua_buf;
}

/* Exported plugin vtable */

static const EngineVtable k_cef_vtable = {
    ENGINE_ABI_VERSION,
    impl_cef_rt_new, impl_cef_rt_free, impl_cef_rt_name, impl_cef_poll_step,
    impl_cef_next_event, impl_cef_event_str0, impl_cef_event_str1,
    impl_cef_view_create, impl_cef_view_resize, impl_cef_view_set_focus,
    impl_cef_view_destroy, impl_cef_view_page_id,
    impl_cef_input_key, impl_cef_input_pointer_move, impl_cef_input_pointer_button,
    impl_cef_input_pointer_leave, impl_cef_input_scroll,
    impl_cef_frame_acquire, impl_cef_frame_copy_shm, impl_cef_frame_release,
    impl_cef_view_load_uri, impl_cef_view_load_alternate_html, impl_cef_view_get_uri,
    impl_cef_view_reload, impl_cef_view_stop_loading, impl_cef_view_go_back,
    impl_cef_view_go_forward, impl_cef_view_set_zoom, impl_cef_view_get_zoom,
    impl_cef_view_eval_js, impl_cef_view_set_background_color,
    impl_cef_view_clear_scripts, impl_cef_view_add_user_script,
    impl_cef_view_clear_styles, impl_cef_view_add_style,
    impl_cef_view_find_search, impl_cef_view_find_next, impl_cef_view_find_prev,
    impl_cef_view_find_finish, impl_cef_view_find_text, impl_cef_view_toggle_inspector,
    impl_cef_set_bool, impl_cef_set_int, impl_cef_set_str, impl_cef_set_strl,
    impl_cef_set_ua, impl_cef_set_dark, impl_cef_set_cookie, impl_cef_set_tls,
    impl_cef_set_cache, impl_cef_set_proxy, impl_cef_set_itp,
    impl_cef_allow_cert, impl_cef_tls_info, impl_cef_tls_pem, impl_cef_clear_cert,
    impl_cef_policy_resp, impl_cef_perm_resp,
    impl_cef_view_set_content_filter, impl_cef_view_clear_content_filters
};

const EngineVtable *engine_impl_vtable(void) { return &k_cef_vtable; }
