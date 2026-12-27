#include "wpe_internal.h"

/* View navigation, scripts, styles, find, and inspector */

void
impl_engine_view_load_uri(EngineRuntime *rt, uint64_t vid, const char *uri)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (slot && slot->view && uri)
        webkit_web_view_load_uri(slot->view, uri);
}

void
impl_engine_view_load_alternate_html(EngineRuntime *rt, uint64_t vid,
                                     const char *html, const char *content_uri)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (slot && slot->view) {
        webkit_web_view_load_alternate_html(slot->view, html ? html : "",
                                            content_uri ? content_uri : "", NULL);
    }
}

const char *
impl_engine_view_get_uri(EngineRuntime *rt, uint64_t vid)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    const char *uri;
    if (!slot || !slot->view)
        return "";
    uri = webkit_web_view_get_uri(slot->view);
    return uri ? uri : "";
}

void
impl_engine_view_reload(EngineRuntime *rt, uint64_t vid, uint32_t bypass_cache)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (!slot || !slot->view)
        return;
    if (bypass_cache)
        webkit_web_view_reload_bypass_cache(slot->view);
    else
        webkit_web_view_reload(slot->view);
}

void
impl_engine_view_stop_loading(EngineRuntime *rt, uint64_t vid)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (slot && slot->view)
        webkit_web_view_stop_loading(slot->view);
}

void
impl_engine_view_go_back(EngineRuntime *rt, uint64_t vid)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (slot && slot->view)
        webkit_web_view_go_back(slot->view);
}

void
impl_engine_view_go_forward(EngineRuntime *rt, uint64_t vid)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (slot && slot->view)
        webkit_web_view_go_forward(slot->view);
}

void
impl_engine_view_set_zoom(EngineRuntime *rt, uint64_t vid, double level)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (slot && slot->view)
        webkit_web_view_set_zoom_level(slot->view, level);
}

double
impl_engine_view_get_zoom(EngineRuntime *rt, uint64_t vid)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    return (slot && slot->view) ? webkit_web_view_get_zoom_level(slot->view) : 1.0;
}

void
impl_engine_view_eval_js(EngineRuntime *rt, uint64_t vid,
                         const char *script, uint32_t isolated_world)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (!slot || !slot->view || !script || !script[0])
        return;
    webkit_web_view_evaluate_javascript(
        slot->view, script, -1,
        isolated_world ? "surf-internal" : NULL,
        NULL, NULL, NULL, NULL);
}

void
impl_engine_view_set_background_color(EngineRuntime *rt, uint64_t vid, uint32_t rgba)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (!slot || !slot->view)
        return;
    slot->bg_color.red = (double)((rgba >> 24) & 0xFFu) / 255.0;
    slot->bg_color.green = (double)((rgba >> 16) & 0xFFu) / 255.0;
    slot->bg_color.blue = (double)((rgba >> 8) & 0xFFu) / 255.0;
    slot->bg_color.alpha = (double)(rgba & 0xFFu) / 255.0;
    slot->has_bg_color = 1u;
    if (!slot->hide_background)
        webkit_web_view_set_background_color(slot->view, &slot->bg_color);
}

void
impl_engine_view_clear_scripts(EngineRuntime *rt, uint64_t vid)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (slot && slot->view) {
        webkit_user_content_manager_remove_all_scripts(
            webkit_web_view_get_user_content_manager(slot->view));
    }
}

void
impl_engine_view_add_user_script(EngineRuntime *rt, uint64_t vid,
                                 const char *script, uint32_t at_start,
                                 uint32_t all_frames, uint32_t isolated_world)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    WebKitUserContentInjectedFrames frames;
    WebKitUserScriptInjectionTime itime;
    WebKitUserScript *us;
    if (!slot || !slot->view || !script || !script[0])
        return;
    frames = all_frames ? WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES
                        : WEBKIT_USER_CONTENT_INJECT_TOP_FRAME;
    itime = at_start ? WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START
                     : WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_END;
    us = isolated_world
         ? webkit_user_script_new_for_world(script, frames, itime,
                                            "surf-internal", NULL, NULL)
         : webkit_user_script_new(script, frames, itime, NULL, NULL);
    webkit_user_content_manager_add_script(
        webkit_web_view_get_user_content_manager(slot->view), us);
    webkit_user_script_unref(us);
}

void
impl_engine_view_clear_styles(EngineRuntime *rt, uint64_t vid)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (slot && slot->view) {
        webkit_user_content_manager_remove_all_style_sheets(
            webkit_web_view_get_user_content_manager(slot->view));
    }
}

void
impl_engine_view_add_style(EngineRuntime *rt, uint64_t vid, const char *css)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    WebKitUserStyleSheet *sheet;
    if (!slot || !slot->view || !css || !css[0])
        return;
    sheet = webkit_user_style_sheet_new(
        css,
        WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES,
        WEBKIT_USER_STYLE_LEVEL_USER,
        NULL, NULL);
    webkit_user_content_manager_add_style_sheet(
        webkit_web_view_get_user_content_manager(slot->view), sheet);
    webkit_user_style_sheet_unref(sheet);
}

void
impl_engine_view_find_search(EngineRuntime *rt, uint64_t vid,
                             const char *text, uint32_t opts)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    guint32 wopts = 0;
    if (!slot || !slot->view)
        return;
    if (opts & ENGINE_FIND_CASE_INSENSITIVE)
        wopts |= WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE;
    if (opts & ENGINE_FIND_WRAP_AROUND)
        wopts |= WEBKIT_FIND_OPTIONS_WRAP_AROUND;
    webkit_find_controller_search(
        webkit_web_view_get_find_controller(slot->view),
        text ? text : "", wopts, G_MAXUINT);
}

void
impl_engine_view_find_next(EngineRuntime *rt, uint64_t vid)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (slot && slot->view)
        webkit_find_controller_search_next(webkit_web_view_get_find_controller(slot->view));
}

void
impl_engine_view_find_prev(EngineRuntime *rt, uint64_t vid)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (slot && slot->view)
        webkit_find_controller_search_previous(webkit_web_view_get_find_controller(slot->view));
}

void
impl_engine_view_find_finish(EngineRuntime *rt, uint64_t vid)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (slot && slot->view)
        webkit_find_controller_search_finish(webkit_web_view_get_find_controller(slot->view));
}

const char *
impl_engine_view_find_text(EngineRuntime *rt, uint64_t vid)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    const char *txt;
    if (!slot || !slot->view)
        return "";
    txt = webkit_find_controller_get_search_text(
        webkit_web_view_get_find_controller(slot->view));
    return txt ? txt : "";
}

void
impl_engine_view_toggle_inspector(EngineRuntime *rt, uint64_t vid, uint32_t allowed)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (slot && slot->view && allowed)
        webkit_web_view_toggle_inspector(slot->view);
}
