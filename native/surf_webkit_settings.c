#include "surf_webkit_internal.h"

/* Settings, context, cookies, TLS, and certificates */

void
impl_surf_set_bool_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id, uint32_t val)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    WebKitSettings *s;
    gboolean b = val ? TRUE : FALSE;
    if (!slot || !slot->view)
        return;
    s = webkit_web_view_get_settings(slot->view);

    switch (setting_id) {
    case SURF_SET_CARET_BROWSING:
        webkit_settings_set_enable_caret_browsing(s, b);
        break;
    case SURF_SET_DNS_PREFETCH:
        webkit_settings_set_enable_dns_prefetching(s, b);
        break;
    case SURF_SET_FILE_URLS_CROSS_ACCESS:
        webkit_settings_set_allow_file_access_from_file_urls(s, b);
        webkit_settings_set_allow_universal_access_from_file_urls(s, b);
        break;
    case SURF_SET_INSPECTOR:
        webkit_settings_set_enable_developer_extras(s, b);
        break;
    case SURF_SET_JAVASCRIPT:
        webkit_settings_set_enable_javascript_markup(s, b);
        break;
    case SURF_SET_STRICT_JAVASCRIPT:
        webkit_settings_set_enable_javascript(s, b);
        break;
    case SURF_SET_LOAD_IMAGES:
        webkit_settings_set_auto_load_images(s, b);
        break;
    case SURF_SET_MEDIA_MANUAL_PLAY:
        webkit_settings_set_media_playback_requires_user_gesture(s, b);
        break;
    case SURF_SET_SITE_QUIRKS:
        webkit_settings_set_enable_site_specific_quirks(s, b);
        break;
    case SURF_SET_SMOOTH_SCROLLING:
        webkit_settings_set_enable_smooth_scrolling(s, b);
        break;
    case SURF_SET_SPELL_CHECKING:
        webkit_web_context_set_spell_checking_enabled(slot->context, b);
        break;
    case SURF_SET_WEBGL:
        webkit_settings_set_enable_webgl(s, b);
        break;
    case SURF_SET_DISK_CACHE_HTML5:
        webkit_settings_set_enable_html5_database(s, b);
        webkit_settings_set_enable_html5_local_storage(s, b);
        break;
    case SURF_SET_HIDE_BACKGROUND: {
        GdkRGBA col = b ? (GdkRGBA){ 0.0, 0.0, 0.0, 0.0 }
                        : (GdkRGBA){ 1.0, 1.0, 1.0, 1.0 };
        webkit_web_view_set_background_color(slot->view, &col);
        break;
    }
    default:
        break;
    }
}

void
impl_surf_set_int_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id, int32_t val)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    WebKitSettings *s;
    if (!slot || !slot->view)
        return;
    s = webkit_web_view_get_settings(slot->view);
    if (setting_id == SURF_SET_FONT_SIZE && val > 0)
        webkit_settings_set_default_font_size(s, (guint32)val);
}

void
impl_surf_set_str_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id, const char *val)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    WebKitSettings *s;
    if (!slot || !slot->view || !val)
        return;
    s = webkit_web_view_get_settings(slot->view);
    if (setting_id == SURF_SET_DEFAULT_CHARSET)
        webkit_settings_set_default_charset(s, val);
}

void
impl_surf_set_str_list_setting(SurfRuntime *rt, uint64_t cid, uint32_t setting_id,
                               const char *joined_csv)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    gchar **parts = NULL;
    const gchar *empty_list[1] = { NULL };
    const gchar *const *langs = empty_list;
    gsize i;

    if (!slot || !slot->context)
        return;

    if (joined_csv && joined_csv[0]) {
        parts = g_strsplit(joined_csv, ",", -1);
        for (i = 0; parts[i]; ++i)
            g_strstrip(parts[i]);
        langs = (const gchar *const *)parts;
    }

    if (setting_id == SURF_SET_PREFERRED_LANGUAGES)
        webkit_web_context_set_preferred_languages(slot->context, langs);
    else if (setting_id == SURF_SET_SPELL_LANGUAGES)
        webkit_web_context_set_spell_checking_languages(slot->context, langs);

    if (parts)
        g_strfreev(parts);
}

const char *
impl_surf_set_user_agent(SurfRuntime *rt, uint64_t cid, const char *full_ua,
                         uint32_t append_surf_ua, const char *version)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    WebKitSettings *s;
    const char *ua;
    if (!slot || !slot->view)
        return "";
    s = webkit_web_view_get_settings(slot->view);
    if (full_ua && full_ua[0]) {
        webkit_settings_set_user_agent(s, full_ua);
    } else if (append_surf_ua) {
        webkit_settings_set_user_agent_with_application_details(
            s, "Surf", (version && version[0]) ? version : "0.1.0");
    }
    ua = webkit_settings_get_user_agent(s);
    return ua ? ua : "";
}

void
impl_surf_set_dark_mode(SurfRuntime *rt, uint32_t enabled)
{
    GtkSettings *gs;
    (void)rt;
    gs = gtk_settings_get_default();
    if (gs)
        g_object_set(gs, "gtk-application-prefer-dark-theme", enabled ? TRUE : FALSE, NULL);
}

void
impl_surf_set_cookie_policy(SurfRuntime *rt, uint64_t cid, uint32_t policy)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    WebKitCookieAcceptPolicy wp = WEBKIT_COOKIE_POLICY_ACCEPT_ALWAYS;
    if (!slot || !slot->context)
        return;
    if (policy == SURF_COOKIE_ACCEPT_NEVER)
        wp = WEBKIT_COOKIE_POLICY_ACCEPT_NEVER;
    else if (policy == SURF_COOKIE_ACCEPT_NO_THIRD_PARTY)
        wp = WEBKIT_COOKIE_POLICY_ACCEPT_NO_THIRD_PARTY;
    webkit_cookie_manager_set_accept_policy(
        webkit_web_context_get_cookie_manager(slot->context), wp);
}

void
impl_surf_set_tls_strict(SurfRuntime *rt, uint64_t cid, uint32_t strict)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (!slot || !slot->view)
        return;
    webkit_website_data_manager_set_tls_errors_policy(
        webkit_web_view_get_website_data_manager(slot->view),
        strict ? WEBKIT_TLS_ERRORS_POLICY_FAIL : WEBKIT_TLS_ERRORS_POLICY_IGNORE);
}

void
impl_surf_set_cache_model(SurfRuntime *rt, uint64_t cid, uint32_t disk_cache)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (!slot || !slot->context)
        return;
    webkit_web_context_set_cache_model(
        slot->context,
        disk_cache ? WEBKIT_CACHE_MODEL_WEB_BROWSER : WEBKIT_CACHE_MODEL_DOCUMENT_VIEWER);
}

uint32_t
impl_surf_allow_tls_cert_file(SurfRuntime *rt, uint64_t cid,
                              const char *cert_path, const char *host)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    GTlsCertificate *cert;
    if (!slot || !slot->context || !cert_path || !cert_path[0] || !host || !host[0])
        return 0;
    cert = g_tls_certificate_new_from_file(cert_path, NULL);
    if (!cert)
        return 0;
    webkit_web_context_allow_tls_certificate_for_host(slot->context, cert, host);
    g_object_unref(cert);
    return 1;
}

uint32_t
impl_surf_get_tls_info(SurfRuntime *rt, uint64_t cid, uint32_t *out_err_flags)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    GTlsCertificate *cert = NULL;
    GTlsCertificateFlags err = 0;
    gboolean ok;

    if (out_err_flags)
        *out_err_flags = 0;
    if (!slot || !slot->view)
        return 0;

    ok = webkit_web_view_get_tls_info(slot->view, &cert, &err);
    g_clear_object(&slot->cert);
    if (ok && cert)
        slot->cert = g_object_ref(cert);
    if (out_err_flags)
        *out_err_flags = (uint32_t)err;
    return ok ? 1u : 0u;
}

void
impl_surf_clear_failed_cert(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    if (slot)
        g_clear_object(&slot->failedcert);
}

void
impl_surf_show_cert_dialog(SurfRuntime *rt, uint64_t cid)
{
    ClientSlot *slot = rt_find_client(rt, cid);
    GTlsCertificate *cert;
    GByteArray *crt = NULL;
    GcrCertificate *gcrt;
    GtkWidget *win;
    GcrCertificateWidget *wcert;

    if (!slot)
        return;
    cert = slot->failedcert ? slot->failedcert : slot->cert;
    if (!cert)
        return;

    g_object_get(cert, "certificate", &crt, NULL);
    if (!crt)
        return;
    gcrt = gcr_simple_certificate_new(crt->data, crt->len);
    g_byte_array_unref(crt);

    win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    wcert = gcr_certificate_widget_new(gcrt);
    g_object_unref(gcrt);

    gtk_container_add(GTK_CONTAINER(win), GTK_WIDGET(wcert));
    gtk_widget_show_all(win);
}
