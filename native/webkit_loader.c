#define _GNU_SOURCE

#include "webkit_loader.h"

#include <dlfcn.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static int                     g_loader_anchor = 0;
static void                   *g_impl_handle   = NULL;
static const SurfBridgeVtable *g_vt            = NULL;

/* Locate and dlopen sibling libwebkit_bridge_impl.so, returning its vtable. */
const SurfBridgeVtable *
surf_ensure_vtable(void)
{
    typedef const SurfBridgeVtable *(*VtableFn)(void);
    Dl_info info;
    void *raw;
    VtableFn fn;
    const char *err;

    if (g_vt)
        return g_vt;

    if (dladdr(&g_loader_anchor, &info) && info.dli_fname && info.dli_fname[0]) {
        const char *slash = strrchr(info.dli_fname, '/');
        if (slash) {
            size_t dir_len = (size_t)(slash - info.dli_fname);
            char path[PATH_MAX];
            if (dir_len + sizeof("/libwebkit_bridge_impl.so") < sizeof(path)) {
                memcpy(path, info.dli_fname, dir_len);
                memcpy(path + dir_len, "/libwebkit_bridge_impl.so",
                       sizeof("/libwebkit_bridge_impl.so"));
                g_impl_handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
            }
        }
    }

    if (!g_impl_handle)
        g_impl_handle = dlopen("libwebkit_bridge_impl.so", RTLD_NOW | RTLD_LOCAL);

    if (!g_impl_handle) {
        err = dlerror();
        fprintf(stderr, "surf: failed to load libwebkit_bridge_impl.so: %s\n",
                err ? err : "unknown error");
        return NULL;
    }

    dlerror();
    raw = dlsym(g_impl_handle, "surf_impl_vtable");
    if (!raw) {
        err = dlerror();
        fprintf(stderr, "surf: missing surf_impl_vtable symbol: %s\n",
                err ? err : "unknown error");
        dlclose(g_impl_handle);
        g_impl_handle = NULL;
        return NULL;
    }

    memcpy(&fn, &raw, sizeof(fn));
    g_vt = fn();
    return g_vt;
}

/* Runtime, bind, client, and view C ABI wrappers */

SurfRuntime *
surf_rt_new(const char *backend_hint)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    return vt ? vt->surf_rt_new(backend_hint) : NULL;
}

void
surf_rt_free(SurfRuntime *rt)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_rt_free(rt);
}

uint32_t
surf_rt_backend_kind(SurfRuntime *rt)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    return vt ? vt->surf_rt_backend_kind(rt) : SURF_BACKEND_OTHER;
}

uint64_t
surf_rt_poll_step(SurfRuntime *rt, const int32_t *extra_fds,
                  uint32_t n_extra_fds, int32_t timeout_ms)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    return vt ? vt->surf_rt_poll_step(rt, extra_fds, n_extra_fds, timeout_ms) : 0;
}

uint32_t
surf_rt_next_event(SurfRuntime *rt, SurfEvent *out_ev)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    return vt ? vt->surf_rt_next_event(rt, out_ev) : 0;
}

const char *
surf_rt_event_str0(SurfRuntime *rt)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    return vt ? vt->surf_rt_event_str0(rt) : "";
}

const char *
surf_rt_event_str1(SurfRuntime *rt)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    return vt ? vt->surf_rt_event_str1(rt) : "";
}

void
surf_rt_set_kiosk(SurfRuntime *rt, uint32_t enabled)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_rt_set_kiosk(rt, enabled);
}

void
surf_rt_clear_binds(SurfRuntime *rt)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_rt_clear_binds(rt);
}

void
surf_rt_add_key_bind(SurfRuntime *rt, uint32_t bind_id, uint32_t mod_mask,
                     uint32_t keyval)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_rt_add_key_bind(rt, bind_id, mod_mask, keyval);
}

void
surf_rt_add_btn_bind(SurfRuntime *rt, uint32_t bind_id, uint32_t target_mask,
                     uint32_t mod_mask, uint32_t button, uint32_t stop_event)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_rt_add_btn_bind(rt, bind_id, target_mask, mod_mask, button, stop_event);
}

uint64_t
surf_client_create(SurfRuntime *rt, uint32_t ephemeral,
                   const char *cache_dir, const char *cookie_file)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    return vt ? vt->surf_client_create(rt, ephemeral, cache_dir, cookie_file) : 0;
}

void
surf_client_show_window(SurfRuntime *rt, uint64_t cid,
                        const char *wm_class, const char *role,
                        int32_t width, int32_t height, uint32_t hide_bg)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_client_show_window(rt, cid, wm_class, role, width, height, hide_bg);
}

void
surf_client_destroy_window(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_client_destroy_window(rt, cid);
}

void
surf_client_stop_and_drop(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_client_stop_and_drop(rt, cid);
}

uint64_t
surf_client_page_id(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    return vt ? vt->surf_client_page_id(rt, cid) : 0;
}

void
surf_client_set_title(SurfRuntime *rt, uint64_t cid, const char *title)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_client_set_title(rt, cid, title);
}

void
surf_client_set_fullscreen(SurfRuntime *rt, uint64_t cid, uint32_t enabled)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_client_set_fullscreen(rt, cid, enabled);
}

void
surf_client_sync_display(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_client_sync_display(rt, cid);
}

void
surf_view_load_uri(SurfRuntime *rt, uint64_t cid, const char *uri)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_load_uri(rt, cid, uri);
}

void
surf_view_load_alternate_html(SurfRuntime *rt, uint64_t cid,
                              const char *html, const char *content_uri)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_load_alternate_html(rt, cid, html, content_uri);
}

const char *
surf_view_get_uri(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    return vt ? vt->surf_view_get_uri(rt, cid) : "";
}

void
surf_view_reload(SurfRuntime *rt, uint64_t cid, uint32_t bypass_cache)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_reload(rt, cid, bypass_cache);
}

void
surf_view_stop_loading(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_stop_loading(rt, cid);
}

void
surf_view_go_back(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_go_back(rt, cid);
}

void
surf_view_go_forward(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_go_forward(rt, cid);
}

void
surf_view_set_zoom(SurfRuntime *rt, uint64_t cid, double level)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_set_zoom(rt, cid, level);
}

double
surf_view_get_zoom(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    return vt ? vt->surf_view_get_zoom(rt, cid) : 1.0;
}

void
surf_view_eval_js(SurfRuntime *rt, uint64_t cid, const char *script,
                  uint32_t isolated_world)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_eval_js(rt, cid, script, isolated_world);
}

void
surf_view_clear_styles(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_clear_styles(rt, cid);
}

void
surf_view_add_style(SurfRuntime *rt, uint64_t cid, const char *css)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_add_style(rt, cid, css);
}

void
surf_view_find_search(SurfRuntime *rt, uint64_t cid, const char *text,
                      uint32_t opts)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_find_search(rt, cid, text, opts);
}

void
surf_view_find_next(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_find_next(rt, cid);
}

void
surf_view_find_prev(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_find_prev(rt, cid);
}

void
surf_view_find_finish(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_find_finish(rt, cid);
}

const char *
surf_view_find_text(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    return vt ? vt->surf_view_find_text(rt, cid) : "";
}

void
surf_view_print(SurfRuntime *rt, uint64_t cid)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_print(rt, cid);
}

void
surf_view_toggle_inspector(SurfRuntime *rt, uint64_t cid, uint32_t allowed)
{
    const SurfBridgeVtable *vt = surf_ensure_vtable();
    if (vt)
        vt->surf_view_toggle_inspector(rt, cid, allowed);
}
