#include "wpe_internal.h"

#include <drm_fourcc.h>
#include <epoxy/egl.h>
#include <fcntl.h>
#include <gbm.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <xf86drm.h>

/* Custom WPEPlatform subclasses for offscreen DMABUF/SHM embedding */

#define EMBED_TYPE_DISPLAY  (embed_display_get_type())
#define EMBED_TYPE_TOPLEVEL (embed_toplevel_get_type())
#define EMBED_TYPE_VIEW     (embed_view_get_type())

G_DECLARE_FINAL_TYPE(EmbedDisplay, embed_display, EMBED, DISPLAY, WPEDisplay)
G_DECLARE_FINAL_TYPE(EmbedToplevel, embed_toplevel, EMBED, TOPLEVEL, WPEToplevel)
G_DECLARE_FINAL_TYPE(EmbedView, embed_view, EMBED, VIEW, WPEView)

struct _EmbedDisplay {
    WPEDisplay         parent;
    WPEDRMDevice      *drm_device;
    int                drm_fd;
    struct gbm_device *gbm_dev;
    EGLDisplay         egl_dpy;
};

struct _EmbedToplevel {
    WPEToplevel parent;
};

struct _EmbedView {
    WPEView   parent;
    ViewSlot *slot;
};

G_DEFINE_FINAL_TYPE(EmbedDisplay, embed_display, WPE_TYPE_DISPLAY)
G_DEFINE_FINAL_TYPE(EmbedToplevel, embed_toplevel, WPE_TYPE_TOPLEVEL)
G_DEFINE_FINAL_TYPE(EmbedView, embed_view, WPE_TYPE_VIEW)

/* DRM render node discovery and GBM/EGL setup */

static int
find_drm_nodes(char *primary_out, size_t plen, char *render_out, size_t rlen)
{
    int count;
    drmDevicePtr *devs;
    int found = 0;
    int i;

    primary_out[0] = '\0';
    render_out[0] = '\0';

    count = drmGetDevices2(0, NULL, 0);
    if (count > 0) {
        devs = g_new0(drmDevicePtr, (gsize)count);
        count = drmGetDevices2(0, devs, count);
        for (i = 0; i < count; ++i) {
            if (devs[i] && (devs[i]->available_nodes & (1 << DRM_NODE_RENDER)) &&
                devs[i]->nodes[DRM_NODE_RENDER]) {
                snprintf(render_out, rlen, "%s", devs[i]->nodes[DRM_NODE_RENDER]);
                if ((devs[i]->available_nodes & (1 << DRM_NODE_PRIMARY)) &&
                    devs[i]->nodes[DRM_NODE_PRIMARY]) {
                    snprintf(primary_out, plen, "%s", devs[i]->nodes[DRM_NODE_PRIMARY]);
                }
                found = 1;
                break;
            }
        }
        drmFreeDevices(devs, count);
        g_free(devs);
    }

    if (!found && access("/dev/dri/renderD128", R_OK | W_OK) == 0) {
        snprintf(render_out, rlen, "%s", "/dev/dri/renderD128");
        found = 1;
    }
    return found;
}

static EGLDisplay
create_gbm_egl_display(struct gbm_device *gbm_dev)
{
    if (!epoxy_has_egl_extension(NULL, "EGL_KHR_platform_gbm"))
        return EGL_NO_DISPLAY;
    if (epoxy_has_egl_extension(NULL, "EGL_EXT_platform_base"))
        return eglGetPlatformDisplayEXT(EGL_PLATFORM_GBM_KHR, gbm_dev, NULL);
    if (epoxy_has_egl_extension(NULL, "EGL_KHR_platform_base"))
        return eglGetPlatformDisplay(EGL_PLATFORM_GBM_KHR, gbm_dev, NULL);
    return EGL_NO_DISPLAY;
}

static void
embed_display_init(EmbedDisplay *self)
{
    self->drm_fd = -1;
    self->egl_dpy = EGL_NO_DISPLAY;
}

static void
embed_display_dispose(GObject *object)
{
    EmbedDisplay *self = EMBED_DISPLAY(object);

    G_OBJECT_CLASS(embed_display_parent_class)->dispose(object);

    g_clear_pointer(&self->drm_device, wpe_drm_device_unref);
    g_clear_pointer(&self->gbm_dev, gbm_device_destroy);
    if (self->drm_fd >= 0) {
        close(self->drm_fd);
        self->drm_fd = -1;
    }
    self->egl_dpy = EGL_NO_DISPLAY;
}

static gboolean
embed_display_connect(WPEDisplay *display, GError **error)
{
    EmbedDisplay *self = EMBED_DISPLAY(display);
    char primary[256];
    char render[256];
    int fd;
    struct gbm_device *gbm;
    EGLDisplay egl;
    (void)error;

    if (!find_drm_nodes(primary, sizeof(primary), render, sizeof(render)))
        return TRUE;

    fd = open(render, O_RDWR | O_CLOEXEC);
    if (fd < 0)
        return TRUE;

    gbm = gbm_create_device(fd);
    if (!gbm) {
        close(fd);
        return TRUE;
    }

    egl = create_gbm_egl_display(gbm);
    if (egl == EGL_NO_DISPLAY) {
        gbm_device_destroy(gbm);
        close(fd);
        return TRUE;
    }

    self->drm_fd = fd;
    self->gbm_dev = gbm;
    self->egl_dpy = egl;
    self->drm_device = wpe_drm_device_new(primary[0] ? primary : NULL, render);
    return TRUE;
}

static WPEDRMDevice *
embed_display_get_drm_device(WPEDisplay *display)
{
    return EMBED_DISPLAY(display)->drm_device;
}

static gpointer
embed_display_get_egl_display(WPEDisplay *display, GError **error)
{
    EmbedDisplay *self = EMBED_DISPLAY(display);
    EGLDisplay egl = EGL_NO_DISPLAY;

    if (self->egl_dpy != EGL_NO_DISPLAY)
        return self->egl_dpy;

    if (epoxy_has_egl_extension(NULL, "EGL_MESA_platform_surfaceless")) {
        if (epoxy_has_egl_extension(NULL, "EGL_EXT_platform_base"))
            egl = eglGetPlatformDisplayEXT(EGL_PLATFORM_SURFACELESS_MESA,
                                           EGL_DEFAULT_DISPLAY, NULL);
        else if (epoxy_has_egl_extension(NULL, "EGL_KHR_platform_base"))
            egl = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA,
                                        EGL_DEFAULT_DISPLAY, NULL);
        if (egl != EGL_NO_DISPLAY)
            return egl;
    }

    g_set_error_literal(error, WPE_EGL_ERROR, WPE_EGL_ERROR_NOT_AVAILABLE,
                        "Failed to create EGL display");
    return NULL;
}

static gboolean
is_single_plane_modifier(uint64_t mod)
{
    uint64_t vendor = mod >> 56;
    if (mod == DRM_FORMAT_MOD_LINEAR || mod == DRM_FORMAT_MOD_INVALID)
        return TRUE;
    if (vendor == 0x01) {
        uint64_t code = mod & 0xFFu;
        return (code == 1 || code == 2 || code == 3 || code == 9);
    }
    return FALSE;
}

static void
append_egl_format_modifiers(WPEBufferFormatsBuilder *builder, EGLDisplay dpy, uint32_t fmt)
{
    EGLint count = 0;
    uint64_t *mods = NULL;
    EGLBoolean *ext_only = NULL;
    EGLint i;

    if (dpy != EGL_NO_DISPLAY &&
        epoxy_has_egl_extension(dpy, "EGL_EXT_image_dma_buf_import_modifiers")) {
        if (eglQueryDmaBufModifiersEXT(dpy, (EGLint)fmt, 0, NULL, NULL, &count) && count > 0) {
            if (count > 64)
                count = 64;
            mods = g_new0(uint64_t, (gsize)count);
            ext_only = g_new0(EGLBoolean, (gsize)count);
            if (eglQueryDmaBufModifiersEXT(dpy, (EGLint)fmt, count, mods, ext_only, &count)) {
                for (i = 0; i < count; ++i) {
                    if (!ext_only[i] && is_single_plane_modifier(mods[i]) &&
                        mods[i] != DRM_FORMAT_MOD_LINEAR) {
                        wpe_buffer_formats_builder_append_format(builder, fmt, mods[i]);
                    }
                }
            }
            g_free(mods);
            g_free(ext_only);
        }
    }
    wpe_buffer_formats_builder_append_format(builder, fmt, DRM_FORMAT_MOD_LINEAR);
}

static WPEBufferFormats *
embed_display_get_preferred_buffer_formats(WPEDisplay *display)
{
    EmbedDisplay *self = EMBED_DISPLAY(display);
    WPEBufferFormatsBuilder *builder;

    if (!self->drm_device)
        return NULL;

    if (self->egl_dpy != EGL_NO_DISPLAY)
        eglInitialize(self->egl_dpy, NULL, NULL);

    builder = wpe_buffer_formats_builder_new(self->drm_device);
    wpe_buffer_formats_builder_append_group(builder, NULL,
                                            WPE_BUFFER_FORMAT_USAGE_RENDERING);
    append_egl_format_modifiers(builder, self->egl_dpy, DRM_FORMAT_XRGB8888);
    append_egl_format_modifiers(builder, self->egl_dpy, DRM_FORMAT_ARGB8888);
    return wpe_buffer_formats_builder_end(builder);
}

static WPEView *
embed_display_create_view(WPEDisplay *display)
{
    return WPE_VIEW(g_object_new(EMBED_TYPE_VIEW, "display", display, NULL));
}

static WPEToplevel *
embed_display_create_toplevel(WPEDisplay *display, guint max_views)
{
    (void)max_views;
    return WPE_TOPLEVEL(g_object_new(EMBED_TYPE_TOPLEVEL, "display", display, NULL));
}

static void
embed_display_class_init(EmbedDisplayClass *klass)
{
    GObjectClass *obj_cls = G_OBJECT_CLASS(klass);
    WPEDisplayClass *dpy_cls = WPE_DISPLAY_CLASS(klass);

    obj_cls->dispose = embed_display_dispose;
    dpy_cls->connect = embed_display_connect;
    dpy_cls->get_drm_device = embed_display_get_drm_device;
    dpy_cls->get_egl_display = embed_display_get_egl_display;
    dpy_cls->get_preferred_buffer_formats = embed_display_get_preferred_buffer_formats;
    dpy_cls->create_view = embed_display_create_view;
    dpy_cls->create_toplevel = embed_display_create_toplevel;
}

/* EmbedToplevel */

static void
embed_toplevel_init(EmbedToplevel *self)
{
    (void)self;
}

static void
embed_toplevel_constructed(GObject *object)
{
    G_OBJECT_CLASS(embed_toplevel_parent_class)->constructed(object);
    wpe_toplevel_state_changed(WPE_TOPLEVEL(object), WPE_TOPLEVEL_STATE_ACTIVE);
}

static gboolean
on_toplevel_resize_view(WPEToplevel *toplevel, WPEView *view, gpointer data)
{
    int w = 0;
    int h = 0;
    (void)data;
    wpe_toplevel_get_size(toplevel, &w, &h);
    wpe_view_resized(view, w, h);
    return FALSE;
}

static gboolean
embed_toplevel_resize(WPEToplevel *toplevel, int width, int height)
{
    wpe_toplevel_resized(toplevel, width, height);
    wpe_toplevel_foreach_view(toplevel, on_toplevel_resize_view, NULL);
    return TRUE;
}

static gboolean
embed_toplevel_set_fullscreen(WPEToplevel *toplevel, gboolean fullscreen)
{
    WPEToplevelState state = wpe_toplevel_get_state(toplevel);
    if (fullscreen)
        state |= WPE_TOPLEVEL_STATE_FULLSCREEN;
    else
        state &= ~WPE_TOPLEVEL_STATE_FULLSCREEN;
    wpe_toplevel_state_changed(toplevel, state);
    return TRUE;
}

static void
embed_toplevel_class_init(EmbedToplevelClass *klass)
{
    GObjectClass *obj_cls = G_OBJECT_CLASS(klass);
    WPEToplevelClass *top_cls = WPE_TOPLEVEL_CLASS(klass);

    obj_cls->constructed = embed_toplevel_constructed;
    top_cls->resize = embed_toplevel_resize;
    top_cls->set_fullscreen = embed_toplevel_set_fullscreen;
}

/* EmbedView */

static void
embed_view_init(EmbedView *self)
{
    self->slot = NULL;
}

static gboolean
embed_view_can_be_mapped(WPEView *view)
{
    (void)view;
    return TRUE;
}

static void
embed_view_set_cursor_from_name(WPEView *view, const char *name)
{
    ViewSlot *slot = EMBED_VIEW(view)->slot;
    EngineEvent ev = {0};

    if (!slot || !slot->rt)
        return;
    ev.kind = ENGINE_EV_CURSOR_CHANGED;
    ev.view_id = slot->id;
    rt_push_event(slot->rt, &ev, name ? name : "default", NULL);
}

static gboolean
embed_view_render_buffer(WPEView *view, WPEBuffer *buffer,
                         const WPERectangle *damage, guint n_damage,
                         GError **error)
{
    ViewSlot *slot = EMBED_VIEW(view)->slot;
    EngineEvent ev = {0};
    (void)damage;
    (void)n_damage;
    (void)error;

    if (!slot || !slot->rt) {
        wpe_view_buffer_rendered(view, buffer);
        wpe_view_buffer_released(view, buffer);
        return TRUE;
    }

    if (slot->pending_buf) {
        WPEBuffer *dropped = slot->pending_buf;
        slot->pending_buf = NULL;
        wpe_view_buffer_rendered(view, dropped);
        wpe_view_buffer_released(view, dropped);
        g_object_unref(dropped);
    }

    slot->pending_buf = g_object_ref(buffer);
    slot->frame_seq++;

    ev.kind = ENGINE_EV_FRAME_READY;
    ev.view_id = slot->id;
    ev.aux_id = slot->frame_seq;
    rt_push_event(slot->rt, &ev, NULL, NULL);
    return TRUE;
}

static void
embed_view_class_init(EmbedViewClass *klass)
{
    WPEViewClass *view_cls = WPE_VIEW_CLASS(klass);

    view_cls->can_be_mapped = embed_view_can_be_mapped;
    view_cls->set_cursor_from_name = embed_view_set_cursor_from_name;
    view_cls->render_buffer = embed_view_render_buffer;
}

/* Internal constructors and slot binding */

WPEDisplay *
embed_display_new(void)
{
    return WPE_DISPLAY(g_object_new(EMBED_TYPE_DISPLAY, NULL));
}

void
embed_view_attach_slot(WPEView *view, ViewSlot *slot)
{
    if (view && EMBED_IS_VIEW(view))
        EMBED_VIEW(view)->slot = slot;
}
