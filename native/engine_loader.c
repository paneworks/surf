#define _GNU_SOURCE

#include "engine_loader.h"

#include <ctype.h>
#include <dlfcn.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int                 g_loader_anchor = 0;
static void               *g_plugin_handle = NULL;
static const EngineVtable *g_vt            = NULL;
static char                g_loaded_name[64];

static int
valid_engine_name(const char *name)
{
    size_t i;
    if (!name || !name[0])
        return 0;
    for (i = 0; name[i]; ++i) {
        unsigned char c = (unsigned char)name[i];
        if (i >= sizeof(g_loaded_name) - 1)
            return 0;
        if (!isalnum(c) && c != '_' && c != '-')
            return 0;
    }
    return 1;
}

static void *
try_open_path(const char *path, int *saw_file, char *last_err, size_t err_cap)
{
    void *h;
    if (!path || !path[0] || access(path, R_OK) != 0)
        return NULL;
    if (saw_file)
        *saw_file = 1;
    dlerror();
    h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!h && last_err && err_cap > 0) {
        const char *e = dlerror();
        snprintf(last_err, err_cap, "%s", e ? e : "unknown error");
    }
    return h;
}

static void *
try_open_dir(const char *dir, size_t dir_len, const char *name, const char *soname,
             int *saw_file, char *last_err, size_t err_cap)
{
    char path[PATH_MAX];
    void *h;
    if (!dir || dir_len == 0)
        return NULL;
    if (snprintf(path, sizeof(path), "%.*s/%s/%s", (int)dir_len, dir, name, soname) < (int)sizeof(path)) {
        h = try_open_path(path, saw_file, last_err, err_cap);
        if (h)
            return h;
    }
    if (snprintf(path, sizeof(path), "%.*s/%s", (int)dir_len, dir, soname) < (int)sizeof(path)) {
        h = try_open_path(path, saw_file, last_err, err_cap);
        if (h)
            return h;
    }
    return NULL;
}

static const EngineVtable *
load_engine_plugin(const char *engine_name)
{
    typedef const EngineVtable *(*VtableFn)(void);
    const char *name = engine_name;
    const char *env_dir;
    const char *xdg;
    const char *home;
    const char *err;
    char soname[96];
    char user_dir[PATH_MAX];
    char last_err[512] = "";
    int saw_file = 0;
    void *handle = NULL;
    void *raw;
    const EngineVtable *vt;
    Dl_info info;
    VtableFn fn;

    if (!name || !name[0]) {
        name = getenv("SURF_ENGINE");
        if (!name || !name[0])
            name = "wpe";
    }
    if (!valid_engine_name(name)) {
        fprintf(stderr, "engine: invalid engine name '%s'\n", name);
        return NULL;
    }

    if (g_vt && strcmp(g_loaded_name, name) == 0)
        return g_vt;

    snprintf(soname, sizeof(soname), "libengine_%s.so", name);

    /* 1. Explicit SURF_ENGINE_DIR override (supports declarative Nix or custom paths). */
    env_dir = getenv("SURF_ENGINE_DIR");
    if (env_dir && env_dir[0])
        handle = try_open_dir(env_dir, strlen(env_dir), name, soname,
                              &saw_file, last_err, sizeof(last_err));

    /* 2. User-installed engines under $XDG_DATA_HOME/surf/engines/<name>/. */
    if (!handle) {
        xdg = getenv("XDG_DATA_HOME");
        home = getenv("HOME");
        if (xdg && xdg[0]) {
            if (snprintf(user_dir, sizeof(user_dir), "%s/surf/engines", xdg) < (int)sizeof(user_dir))
                handle = try_open_dir(user_dir, strlen(user_dir), name, soname,
                                      &saw_file, last_err, sizeof(last_err));
        } else if (home && home[0]) {
            if (snprintf(user_dir, sizeof(user_dir), "%s/.local/share/surf/engines", home) < (int)sizeof(user_dir))
                handle = try_open_dir(user_dir, strlen(user_dir), name, soname,
                                      &saw_file, last_err, sizeof(last_err));
        }
    }

    /* 3. Co-located beside libengine.so (dev tree or bundled Nix layout). */
    if (!handle && dladdr(&g_loader_anchor, &info) && info.dli_fname && info.dli_fname[0]) {
        const char *slash = strrchr(info.dli_fname, '/');
        if (slash)
            handle = try_open_dir(info.dli_fname, (size_t)(slash - info.dli_fname),
                                  name, soname, &saw_file, last_err, sizeof(last_err));
    }

    /* 4. Dynamic linker search path fallback. */
    if (!handle) {
        dlerror();
        handle = dlopen(soname, RTLD_NOW | RTLD_LOCAL);
    }

    if (!handle) {
        if (saw_file && last_err[0]) {
            fprintf(stderr, "engine: failed to load %s: %s\n", soname, last_err);
        } else {
            fprintf(stderr, "engine: '%s' is not installed — run: surf engine install %s\n",
                    name, name);
        }
        return NULL;
    }

    dlerror();
    raw = dlsym(handle, "engine_impl_vtable");
    if (!raw) {
        err = dlerror();
        fprintf(stderr, "engine: missing engine_impl_vtable in %s: %s\n",
                soname, err ? err : "unknown error");
        dlclose(handle);
        return NULL;
    }

    memcpy(&fn, &raw, sizeof(fn));
    vt = fn();
    if (!vt || vt->abi_version != ENGINE_ABI_VERSION) {
        fprintf(stderr, "engine: ABI mismatch for '%s' (plugin=%u, host=%u) — run: surf engine update %s\n",
                name, vt ? vt->abi_version : 0u, ENGINE_ABI_VERSION, name);
        dlclose(handle);
        return NULL;
    }

    if (g_plugin_handle)
        dlclose(g_plugin_handle);
    g_plugin_handle = handle;
    g_vt = vt;
    snprintf(g_loaded_name, sizeof(g_loaded_name), "%s", name);
    return g_vt;
}

const EngineVtable *
engine_active_vtable(void)
{
    return g_vt;
}

/* Runtime lifecycle and event polling */

EngineRuntime *
engine_rt_new(const char *engine_name)
{
    const EngineVtable *vt = load_engine_plugin(engine_name);
    return (vt && vt->engine_rt_new) ? vt->engine_rt_new() : NULL;
}

void
engine_rt_free(EngineRuntime *rt)
{
    if (g_vt && g_vt->engine_rt_free)
        g_vt->engine_rt_free(rt);
}

const char *
engine_rt_name(EngineRuntime *rt)
{
    return (g_vt && g_vt->engine_rt_name) ? g_vt->engine_rt_name(rt) : "";
}

uint64_t
engine_rt_poll_step(EngineRuntime *rt, const int32_t *extra_fds,
                    size_t n_fds, int32_t timeout_ms)
{
    if (!g_vt || !g_vt->engine_rt_poll_step)
        return 0;
    return g_vt->engine_rt_poll_step(rt, extra_fds, n_fds, timeout_ms);
}

uint32_t
engine_rt_next_event(EngineRuntime *rt, EngineEvent *out_ev)
{
    if (!g_vt || !g_vt->engine_rt_next_event)
        return 0;
    return g_vt->engine_rt_next_event(rt, out_ev);
}

const char *
engine_rt_event_str0(EngineRuntime *rt)
{
    return (g_vt && g_vt->engine_rt_event_str0) ? g_vt->engine_rt_event_str0(rt) : "";
}

const char *
engine_rt_event_str1(EngineRuntime *rt)
{
    return (g_vt && g_vt->engine_rt_event_str1) ? g_vt->engine_rt_event_str1(rt) : "";
}

/* View lifecycle */

uint64_t
engine_view_create(EngineRuntime *rt, uint32_t ephemeral,
                   const char *cache_dir, const char *cookie_file,
                   int32_t width, int32_t height, double scale)
{
    if (!g_vt || !g_vt->engine_view_create)
        return 0;
    return g_vt->engine_view_create(rt, ephemeral, cache_dir, cookie_file,
                                    width, height, scale);
}

void
engine_view_resize(EngineRuntime *rt, uint64_t vid,
                   int32_t width, int32_t height, double scale)
{
    if (g_vt && g_vt->engine_view_resize)
        g_vt->engine_view_resize(rt, vid, width, height, scale);
}

void
engine_view_set_focus(EngineRuntime *rt, uint64_t vid, uint32_t focused)
{
    if (g_vt && g_vt->engine_view_set_focus)
        g_vt->engine_view_set_focus(rt, vid, focused);
}

void
engine_view_destroy(EngineRuntime *rt, uint64_t vid)
{
    if (g_vt && g_vt->engine_view_destroy)
        g_vt->engine_view_destroy(rt, vid);
}

uint64_t
engine_view_page_id(EngineRuntime *rt, uint64_t vid)
{
    return (g_vt && g_vt->engine_view_page_id) ? g_vt->engine_view_page_id(rt, vid) : 0;
}

/* Input injection */

void
engine_input_key(EngineRuntime *rt, uint64_t vid, uint32_t pressed,
                 uint32_t time_ms, uint32_t mods,
                 uint32_t keycode, uint32_t keyval)
{
    if (g_vt && g_vt->engine_input_key)
        g_vt->engine_input_key(rt, vid, pressed, time_ms, mods, keycode, keyval);
}

void
engine_input_pointer_move(EngineRuntime *rt, uint64_t vid,
                          uint32_t time_ms, uint32_t mods,
                          double x, double y)
{
    if (g_vt && g_vt->engine_input_pointer_move)
        g_vt->engine_input_pointer_move(rt, vid, time_ms, mods, x, y);
}

void
engine_input_pointer_button(EngineRuntime *rt, uint64_t vid,
                            uint32_t pressed, uint32_t time_ms,
                            uint32_t mods, uint32_t button,
                            double x, double y)
{
    if (g_vt && g_vt->engine_input_pointer_button)
        g_vt->engine_input_pointer_button(rt, vid, pressed, time_ms,
                                          mods, button, x, y);
}

void
engine_input_pointer_leave(EngineRuntime *rt, uint64_t vid,
                           uint32_t time_ms, double x, double y)
{
    if (g_vt && g_vt->engine_input_pointer_leave)
        g_vt->engine_input_pointer_leave(rt, vid, time_ms, x, y);
}

void
engine_input_scroll(EngineRuntime *rt, uint64_t vid, uint32_t time_ms,
                    uint32_t mods, double dx, double dy,
                    uint32_t precise, double x, double y)
{
    if (g_vt && g_vt->engine_input_scroll)
        g_vt->engine_input_scroll(rt, vid, time_ms, mods, dx, dy, precise, x, y);
}

/* Frame handoff */

uint32_t
engine_frame_acquire(EngineRuntime *rt, uint64_t vid, EngineFrame *out_frame)
{
    if (!g_vt || !g_vt->engine_frame_acquire)
        return 0;
    return g_vt->engine_frame_acquire(rt, vid, out_frame);
}

uint32_t
engine_frame_copy_shm(EngineRuntime *rt, uint64_t vid, uint8_t *dst, size_t dst_len)
{
    if (!g_vt || !g_vt->engine_frame_copy_shm)
        return 0;
    return g_vt->engine_frame_copy_shm(rt, vid, dst, dst_len);
}

void
engine_frame_release(EngineRuntime *rt, uint64_t vid, uint64_t frame_id)
{
    if (g_vt && g_vt->engine_frame_release)
        g_vt->engine_frame_release(rt, vid, frame_id);
}
