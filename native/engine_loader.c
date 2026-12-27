#define _GNU_SOURCE

#include "engine_loader.h"

#include <ctype.h>
#include <dlfcn.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
try_open_dir(const char *dir, size_t dir_len, const char *soname)
{
    char path[PATH_MAX];
    size_t so_len = strlen(soname);
    if (dir_len == 0 || dir_len + 1 + so_len + 1 > sizeof(path))
        return NULL;
    memcpy(path, dir, dir_len);
    path[dir_len] = '/';
    memcpy(path + dir_len + 1, soname, so_len + 1);
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}

static const EngineVtable *
load_engine_plugin(const char *engine_name)
{
    typedef const EngineVtable *(*VtableFn)(void);
    const char *name = engine_name;
    const char *env_dir;
    const char *err;
    char soname[96];
    void *handle = NULL;
    void *raw;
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

    if (dladdr(&g_loader_anchor, &info) && info.dli_fname && info.dli_fname[0]) {
        const char *slash = strrchr(info.dli_fname, '/');
        if (slash)
            handle = try_open_dir(info.dli_fname, (size_t)(slash - info.dli_fname), soname);
    }

    if (!handle) {
        env_dir = getenv("SURF_ENGINE_DIR");
        if (env_dir && env_dir[0])
            handle = try_open_dir(env_dir, strlen(env_dir), soname);
    }

    if (!handle)
        handle = dlopen(soname, RTLD_NOW | RTLD_LOCAL);

    if (!handle) {
        err = dlerror();
        fprintf(stderr, "engine: failed to load %s: %s\n",
                soname, err ? err : "unknown error");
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
    if (g_plugin_handle)
        dlclose(g_plugin_handle);
    g_plugin_handle = handle;
    g_vt = fn();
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
