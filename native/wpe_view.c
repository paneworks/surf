#include "wpe_internal.h"

#include <drm_fourcc.h>
#include <string.h>

static WPEModifiers
map_mods(uint32_t mods)
{
    WPEModifiers out = 0;
    if (mods & (1u << 0))
        out |= WPE_MODIFIER_KEYBOARD_SHIFT;
    if (mods & (1u << 2))
        out |= WPE_MODIFIER_KEYBOARD_CONTROL;
    if (mods & (1u << 3))
        out |= WPE_MODIFIER_KEYBOARD_ALT;
    if (mods & (1u << 6))
        out |= WPE_MODIFIER_KEYBOARD_META;
    return out;
}

static void
release_buffer_slot(WPEView *wpe_view, WPEBuffer **buf_ptr, int notify_rendered)
{
    WPEBuffer *buf = *buf_ptr;
    if (!buf)
        return;
    *buf_ptr = NULL;
    if (wpe_view) {
        if (notify_rendered)
            wpe_view_buffer_rendered(wpe_view, buf);
        wpe_view_buffer_released(wpe_view, buf);
    }
    g_object_unref(buf);
}

/* View slot lifecycle */

ViewSlot *
setup_view_slot(EngineRuntime *rt, WebKitWebView *view,
                int32_t width, int32_t height, double scale,
                uint32_t connect_downloads)
{
    ViewSlot *slot;
    int32_t w = (width > 0) ? width : 800;
    int32_t h = (height > 0) ? height : 600;
    double sc = (scale > 0.0) ? scale : 1.0;

    slot = g_new0(ViewSlot, 1);
    slot->id = rt->next_id++;
    slot->rt = rt;
    slot->view = view;
    slot->wpe_view = webkit_web_view_get_wpe_view(view);
    slot->context = webkit_web_view_get_context(view);
    slot->session = webkit_web_view_get_network_session(view);
    slot->width = w;
    slot->height = h;
    slot->scale = sc;

    if (slot->wpe_view) {
        embed_view_attach_slot(slot->wpe_view, slot);
        slot->toplevel = wpe_display_create_toplevel(rt->display, 1);
        if (slot->toplevel) {
            wpe_toplevel_scale_changed(slot->toplevel, sc);
            wpe_view_set_toplevel(slot->wpe_view, slot->toplevel);
            wpe_toplevel_resize(slot->toplevel, w, h);
        } else {
            wpe_view_resized(slot->wpe_view, w, h);
        }
        wpe_view_set_visible(slot->wpe_view, TRUE);
        wpe_view_map(slot->wpe_view);
        wpe_view_focus_in(slot->wpe_view);
    }

    g_ptr_array_add(rt->views, slot);
    if (connect_downloads && slot->session) {
        slot->owns_session_sig = 1u;
        g_signal_connect(G_OBJECT(slot->session), "download-started",
                         G_CALLBACK(on_download_started), slot);
    }
    connect_view_signals(slot);
    wpe_content_attach(slot);
    return slot;
}

void
free_view_slot(ViewSlot *slot)
{
    if (!slot)
        return;

    wpe_content_detach(slot);

    if (slot->owns_session_sig && slot->session)
        g_signal_handlers_disconnect_by_data(slot->session, slot);

    if (slot->wpe_view) {
        embed_view_attach_slot(slot->wpe_view, NULL);
        release_buffer_slot(slot->wpe_view, &slot->pending_buf, 1);
        release_buffer_slot(slot->wpe_view, &slot->acquired_buf, 1);
        release_buffer_slot(slot->wpe_view, &slot->committed_buf, 0);
        wpe_view_focus_out(slot->wpe_view);
        wpe_view_unmap(slot->wpe_view);
        wpe_view_set_toplevel(slot->wpe_view, NULL);
        slot->wpe_view = NULL;
    } else {
        g_clear_object(&slot->pending_buf);
        g_clear_object(&slot->acquired_buf);
        g_clear_object(&slot->committed_buf);
    }

    g_clear_object(&slot->toplevel);
    if (slot->view) {
        g_signal_handlers_disconnect_by_data(slot->view, slot);
        webkit_web_view_stop_loading(slot->view);
        g_object_unref(slot->view);
        slot->view = NULL;
    }

    g_clear_object(&slot->mousepos);
    g_clear_object(&slot->cert);
    g_clear_object(&slot->failedcert);
    g_free(slot->tls_pem);
    g_free(slot);
}

uint64_t
impl_engine_view_create(EngineRuntime *rt, uint32_t ephemeral,
                        const char *cache_dir, const char *cookie_file,
                        int32_t width, int32_t height, double scale)
{
    WebKitSettings *settings;
    WebKitUserContentManager *ucm;
    WebKitWebContext *ctx;
    WebKitNetworkSession *sess;
    WebKitWebView *view;
    ViewSlot *slot;

    if (!rt || !rt->display)
        return 0;

    settings = webkit_settings_new();
    webkit_settings_set_enable_2d_canvas_acceleration(settings, TRUE);
    ucm = webkit_user_content_manager_new();
    ctx = webkit_web_context_new();

    if (ephemeral) {
        sess = webkit_network_session_new_ephemeral();
    } else {
        const char *sep = (cache_dir && cache_dir[0]) ? strchr(cache_dir, '|') : NULL;
        if (sep) {
            gchar *ddir = (sep > cache_dir)
                          ? g_strndup(cache_dir, (gsize)(sep - cache_dir))
                          : NULL;
            const char *cdir = sep[1] ? (sep + 1) : NULL;
            sess = webkit_network_session_new(ddir, cdir);
            g_free(ddir);
        } else {
            const char *cdir = (cache_dir && cache_dir[0]) ? cache_dir : NULL;
            sess = webkit_network_session_new(cdir, cdir);
        }
        if (cookie_file && cookie_file[0]) {
            webkit_cookie_manager_set_persistent_storage(
                webkit_network_session_get_cookie_manager(sess),
                cookie_file, WEBKIT_COOKIE_PERSISTENT_STORAGE_TEXT);
        }
    }

    view = WEBKIT_WEB_VIEW(g_object_new(
        WEBKIT_TYPE_WEB_VIEW,
        "display", rt->display,
        "settings", settings,
        "web-context", ctx,
        "network-session", sess,
        "user-content-manager", ucm,
        NULL));
    g_object_unref(settings);
    g_object_unref(ucm);
    g_object_unref(ctx);
    g_object_unref(sess);

    slot = setup_view_slot(rt, view, width, height, scale, 1u);
    return slot ? slot->id : 0;
}

void
impl_engine_view_resize(EngineRuntime *rt, uint64_t vid,
                        int32_t width, int32_t height, double scale)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (!slot || width <= 0 || height <= 0)
        return;

    slot->width = width;
    slot->height = height;
    if (scale > 0.0)
        slot->scale = scale;

    if (slot->toplevel) {
        if (scale > 0.0)
            wpe_toplevel_scale_changed(slot->toplevel, scale);
        wpe_toplevel_resize(slot->toplevel, width, height);
    } else if (slot->wpe_view) {
        wpe_view_resized(slot->wpe_view, width, height);
    }
}

void
impl_engine_view_set_focus(EngineRuntime *rt, uint64_t vid, uint32_t focused)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (!slot || !slot->wpe_view)
        return;
    if (focused)
        wpe_view_focus_in(slot->wpe_view);
    else
        wpe_view_focus_out(slot->wpe_view);
}

void
impl_engine_view_destroy(EngineRuntime *rt, uint64_t vid)
{
    guint i;
    if (!rt || vid == 0)
        return;
    for (i = 0; i < rt->views->len; ++i) {
        ViewSlot *s = (ViewSlot *)g_ptr_array_index(rt->views, i);
        if (s && s->id == vid) {
            g_ptr_array_remove_index_fast(rt->views, i);
            free_view_slot(s);
            return;
        }
    }
}

uint64_t
impl_engine_view_page_id(EngineRuntime *rt, uint64_t vid)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    return (slot && slot->view) ? webkit_web_view_get_page_id(slot->view) : 0;
}

/* Input injection */

void
impl_engine_input_key(EngineRuntime *rt, uint64_t vid, uint32_t pressed,
                      uint32_t time_ms, uint32_t mods,
                      uint32_t keycode, uint32_t keyval)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    WPEEvent *ev;
    if (!slot || !slot->wpe_view)
        return;
    ev = wpe_event_keyboard_new(
        pressed ? WPE_EVENT_KEYBOARD_KEY_DOWN : WPE_EVENT_KEYBOARD_KEY_UP,
        slot->wpe_view, WPE_INPUT_SOURCE_KEYBOARD,
        time_ms, map_mods(mods), keycode, keyval);
    wpe_view_event(slot->wpe_view, ev);
    wpe_event_unref(ev);
}

void
impl_engine_input_pointer_move(EngineRuntime *rt, uint64_t vid,
                               uint32_t time_ms, uint32_t mods,
                               double x, double y)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    WPEModifiers wmods = map_mods(mods);
    WPEEvent *ev;
    double dx;
    double dy;

    if (!slot || !slot->wpe_view)
        return;

    if (!slot->pointer_inside) {
        WPEEvent *enter = wpe_event_pointer_move_new(
            WPE_EVENT_POINTER_ENTER, slot->wpe_view, WPE_INPUT_SOURCE_MOUSE,
            time_ms, wmods, x, y, 0.0, 0.0);
        wpe_view_event(slot->wpe_view, enter);
        wpe_event_unref(enter);
        slot->pointer_inside = 1u;
        slot->last_x = x;
        slot->last_y = y;
    }

    dx = x - slot->last_x;
    dy = y - slot->last_y;
    slot->last_x = x;
    slot->last_y = y;

    ev = wpe_event_pointer_move_new(
        WPE_EVENT_POINTER_MOVE, slot->wpe_view, WPE_INPUT_SOURCE_MOUSE,
        time_ms, wmods, x, y, dx, dy);
    wpe_view_event(slot->wpe_view, ev);
    wpe_event_unref(ev);
}

void
impl_engine_input_pointer_button(EngineRuntime *rt, uint64_t vid,
                                 uint32_t pressed, uint32_t time_ms,
                                 uint32_t mods, uint32_t button,
                                 double x, double y)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    guint presses;
    WPEEvent *ev;
    if (!slot || !slot->wpe_view)
        return;

    presses = pressed
              ? wpe_view_compute_press_count(slot->wpe_view, x, y, button, time_ms)
              : 0u;
    ev = wpe_event_pointer_button_new(
        pressed ? WPE_EVENT_POINTER_DOWN : WPE_EVENT_POINTER_UP,
        slot->wpe_view, WPE_INPUT_SOURCE_MOUSE,
        time_ms, map_mods(mods), button, x, y, presses);
    wpe_view_event(slot->wpe_view, ev);
    wpe_event_unref(ev);
}

void
impl_engine_input_pointer_leave(EngineRuntime *rt, uint64_t vid,
                                uint32_t time_ms, double x, double y)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    WPEEvent *ev;
    if (!slot || !slot->wpe_view)
        return;
    slot->pointer_inside = 0u;
    ev = wpe_event_pointer_move_new(
        WPE_EVENT_POINTER_LEAVE, slot->wpe_view, WPE_INPUT_SOURCE_MOUSE,
        time_ms, 0, x, y, 0.0, 0.0);
    wpe_view_event(slot->wpe_view, ev);
    wpe_event_unref(ev);
}

void
impl_engine_input_scroll(EngineRuntime *rt, uint64_t vid, uint32_t time_ms,
                         uint32_t mods, double dx, double dy,
                         uint32_t precise, double x, double y)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    WPEEvent *ev;
    double wdx;
    double wdy;
    if (!slot || !slot->wpe_view)
        return;
    /* WPE WebEventFactory multiplies precise touchpad deltas by 2.5 and uses negative=down. */
    if (precise) {
        wdx = -dx / 2.5;
        wdy = -dy / 2.5;
    } else {
        wdx = -dx;
        wdy = -dy;
    }
    ev = wpe_event_scroll_new(
        slot->wpe_view,
        precise ? WPE_INPUT_SOURCE_TOUCHPAD : WPE_INPUT_SOURCE_MOUSE,
        time_ms, map_mods(mods), wdx, wdy,
        precise ? TRUE : FALSE, FALSE, x, y);
    wpe_view_event(slot->wpe_view, ev);
    wpe_event_unref(ev);
}

/* Frame handoff */

uint32_t
impl_engine_frame_acquire(EngineRuntime *rt, uint64_t vid, EngineFrame *out_frame)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    WPEBuffer *buf;

    if (!slot || !out_frame || !slot->pending_buf)
        return 0;

    if (slot->acquired_buf)
        release_buffer_slot(slot->wpe_view, &slot->acquired_buf, 1);

    buf = slot->pending_buf;
    slot->pending_buf = NULL;
    slot->acquired_buf = buf;
    slot->acquired_seq = slot->frame_seq;

    memset(out_frame, 0, sizeof(*out_frame));
    out_frame->width = (uint32_t)wpe_buffer_get_width(buf);
    out_frame->height = (uint32_t)wpe_buffer_get_height(buf);
    out_frame->fd = -1;
    out_frame->frame_id = slot->acquired_seq;
    out_frame->buf_id = (uint64_t)(uintptr_t)buf;

    if (WPE_IS_BUFFER_DMA_BUF(buf)) {
        WPEBufferDMABuf *dmabuf = WPE_BUFFER_DMA_BUF(buf);
        guint32 np = wpe_buffer_dma_buf_get_n_planes(dmabuf);
        uint64_t mod = wpe_buffer_dma_buf_get_modifier(dmabuf);
        if (np == 1u) {
            out_frame->kind = ENGINE_FRAME_DMABUF;
            out_frame->format = wpe_buffer_dma_buf_get_format(dmabuf);
            out_frame->n_planes = np;
            out_frame->fd = wpe_buffer_dma_buf_get_fd(dmabuf, 0);
            out_frame->offset = wpe_buffer_dma_buf_get_offset(dmabuf, 0);
            out_frame->stride = wpe_buffer_dma_buf_get_stride(dmabuf, 0);
            out_frame->mod_lo = (uint32_t)(mod & 0xFFFFFFFFu);
            out_frame->mod_hi = (uint32_t)(mod >> 32);
        } else {
            out_frame->kind = ENGINE_FRAME_SHM;
            out_frame->format = DRM_FORMAT_ARGB8888;
            out_frame->stride = out_frame->width * 4u;
            out_frame->n_planes = 1u;
        }
    } else if (WPE_IS_BUFFER_SHM(buf)) {
        WPEBufferSHM *shm = WPE_BUFFER_SHM(buf);
        out_frame->kind = ENGINE_FRAME_SHM;
        out_frame->format = DRM_FORMAT_ARGB8888;
        out_frame->stride = (uint32_t)wpe_buffer_shm_get_stride(shm);
        out_frame->n_planes = 1u;
    } else {
        out_frame->kind = ENGINE_FRAME_SHM;
        out_frame->format = DRM_FORMAT_ARGB8888;
        out_frame->stride = out_frame->width * 4u;
        out_frame->n_planes = 1u;
    }
    return 1u;
}

uint32_t
impl_engine_frame_copy_shm(EngineRuntime *rt, uint64_t vid, uint8_t *dst, size_t dst_len)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    WPEBuffer *buf;
    GBytes *bytes = NULL;
    gboolean own_bytes = FALSE;
    const void *src;
    gsize len = 0;
    size_t n;

    if (!slot || !dst || dst_len == 0)
        return 0;
    buf = slot->acquired_buf ? slot->acquired_buf : slot->committed_buf;
    if (!buf)
        return 0;

    if (WPE_IS_BUFFER_SHM(buf)) {
        bytes = wpe_buffer_shm_get_data(WPE_BUFFER_SHM(buf));
    } else {
        bytes = wpe_buffer_import_to_pixels(buf, NULL);
        own_bytes = TRUE;
    }
    if (!bytes)
        return 0;

    src = g_bytes_get_data(bytes, &len);
    n = (len < dst_len) ? (size_t)len : dst_len;
    if (src && n > 0)
        memcpy(dst, src, n);
    if (own_bytes)
        g_bytes_unref(bytes);
    return (uint32_t)n;
}

void
impl_engine_frame_release(EngineRuntime *rt, uint64_t vid, uint64_t frame_id)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    WPEBuffer *cur;

    if (!slot || !slot->acquired_buf)
        return;
    if (frame_id != 0 && frame_id != slot->acquired_seq)
        return;

    cur = slot->acquired_buf;
    slot->acquired_buf = NULL;
    if (slot->wpe_view)
        wpe_view_buffer_rendered(slot->wpe_view, cur);
    if (slot->committed_buf) {
        if (slot->wpe_view)
            wpe_view_buffer_released(slot->wpe_view, slot->committed_buf);
        g_object_unref(slot->committed_buf);
    }
    slot->committed_buf = cur;
}
