#include "wpe_internal.h"

#include <string.h>

/* Settings, cookies, TLS, certificates, and async responses */

void
impl_engine_set_bool_setting(EngineRuntime *rt, uint64_t vid,
                             uint32_t setting_id, uint32_t val)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    WebKitSettings *s;
    gboolean b = val ? TRUE : FALSE;
    if (!slot || !slot->view)
        return;
    s = webkit_web_view_get_settings(slot->view);

    switch (setting_id) {
    case ENGINE_SET_CARET_BROWSING:
        webkit_settings_set_enable_caret_browsing(s, b);
        break;
    case ENGINE_SET_DNS_PREFETCH:
        webkit_settings_set_enable_dns_prefetching(s, b);
        break;
    case ENGINE_SET_FILE_URLS_CROSS_ACCESS:
        webkit_settings_set_allow_file_access_from_file_urls(s, b);
        webkit_settings_set_allow_universal_access_from_file_urls(s, b);
        break;
    case ENGINE_SET_INSPECTOR:
        webkit_settings_set_enable_developer_extras(s, b);
        break;
    case ENGINE_SET_JAVASCRIPT:
        webkit_settings_set_enable_javascript_markup(s, b);
        break;
    case ENGINE_SET_STRICT_JAVASCRIPT:
        webkit_settings_set_enable_javascript(s, b);
        break;
    case ENGINE_SET_LOAD_IMAGES:
        webkit_settings_set_auto_load_images(s, b);
        break;
    case ENGINE_SET_MEDIA_MANUAL_PLAY:
        webkit_settings_set_media_playback_requires_user_gesture(s, b);
        break;
    case ENGINE_SET_SITE_QUIRKS:
        webkit_settings_set_enable_site_specific_quirks(s, b);
        break;
    case ENGINE_SET_SMOOTH_SCROLLING:
        webkit_settings_set_enable_smooth_scrolling(s, b);
        break;
    case ENGINE_SET_SPELL_CHECKING:
        if (slot->context)
            webkit_web_context_set_spell_checking_enabled(slot->context, b);
        break;
    case ENGINE_SET_WEBGL:
        webkit_settings_set_enable_webgl(s, b);
        break;
    case ENGINE_SET_DISK_CACHE_HTML5:
        webkit_settings_set_enable_html5_database(s, b);
        webkit_settings_set_enable_html5_local_storage(s, b);
        break;
    case ENGINE_SET_HIDE_BACKGROUND: {
        WebKitColor col;
        slot->hide_background = b ? 1u : 0u;
        if (b)
            col = (WebKitColor){ 0.0, 0.0, 0.0, 0.0 };
        else if (slot->has_bg_color)
            col = slot->bg_color;
        else
            col = (WebKitColor){ 1.0, 1.0, 1.0, 1.0 };
        webkit_web_view_set_background_color(slot->view, &col);
        break;
    }
    default:
        break;
    }
}

void
impl_engine_set_int_setting(EngineRuntime *rt, uint64_t vid,
                            uint32_t setting_id, int32_t val)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    WebKitSettings *s;
    if (!slot || !slot->view)
        return;
    s = webkit_web_view_get_settings(slot->view);
    if (setting_id == ENGINE_SET_FONT_SIZE && val > 0)
        webkit_settings_set_default_font_size(s, (guint32)val);
}

void
impl_engine_set_str_setting(EngineRuntime *rt, uint64_t vid,
                            uint32_t setting_id, const char *val)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    WebKitSettings *s;
    if (!slot || !slot->view || !val)
        return;
    s = webkit_web_view_get_settings(slot->view);
    if (setting_id == ENGINE_SET_DEFAULT_CHARSET)
        webkit_settings_set_default_charset(s, val);
}

void
impl_engine_set_str_list_setting(EngineRuntime *rt, uint64_t vid,
                                 uint32_t setting_id, const char *joined_csv)
{
    ViewSlot *slot = rt_find_view(rt, vid);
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

    if (setting_id == ENGINE_SET_PREFERRED_LANGUAGES)
        webkit_web_context_set_preferred_languages(slot->context, langs);
    else if (setting_id == ENGINE_SET_SPELL_LANGUAGES)
        webkit_web_context_set_spell_checking_languages(slot->context, langs);

    if (parts)
        g_strfreev(parts);
}

const char *
impl_engine_set_user_agent(EngineRuntime *rt, uint64_t vid, const char *full_ua,
                           uint32_t append_surf_ua, const char *version)
{
    ViewSlot *slot = rt_find_view(rt, vid);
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
impl_engine_set_dark_mode(EngineRuntime *rt, uint32_t enabled)
{
    WPESettings *ws = (rt && rt->display) ? wpe_display_get_settings(rt->display) : NULL;
    if (ws) {
        wpe_settings_set_boolean(ws, WPE_SETTING_DARK_MODE,
                                 enabled ? TRUE : FALSE,
                                 WPE_SETTINGS_SOURCE_APPLICATION, NULL);
    }
}

void
impl_engine_set_cookie_policy(EngineRuntime *rt, uint64_t vid, uint32_t policy)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    WebKitCookieAcceptPolicy wp = WEBKIT_COOKIE_POLICY_ACCEPT_ALWAYS;
    if (!slot || !slot->session)
        return;
    if (policy == ENGINE_COOKIE_ACCEPT_NEVER)
        wp = WEBKIT_COOKIE_POLICY_ACCEPT_NEVER;
    else if (policy == ENGINE_COOKIE_ACCEPT_NO_THIRD_PARTY)
        wp = WEBKIT_COOKIE_POLICY_ACCEPT_NO_THIRD_PARTY;
    webkit_cookie_manager_set_accept_policy(
        webkit_network_session_get_cookie_manager(slot->session), wp);
}

void
impl_engine_set_tls_strict(EngineRuntime *rt, uint64_t vid, uint32_t strict)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (!slot || !slot->session)
        return;
    webkit_network_session_set_tls_errors_policy(
        slot->session,
        strict ? WEBKIT_TLS_ERRORS_POLICY_FAIL : WEBKIT_TLS_ERRORS_POLICY_IGNORE);
}

void
impl_engine_set_cache_model(EngineRuntime *rt, uint64_t vid, uint32_t disk_cache)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (!slot || !slot->context)
        return;
    webkit_web_context_set_cache_model(
        slot->context,
        disk_cache ? WEBKIT_CACHE_MODEL_WEB_BROWSER : WEBKIT_CACHE_MODEL_DOCUMENT_VIEWER);
}

void
impl_engine_set_proxy(EngineRuntime *rt, uint64_t vid, uint32_t mode,
                      const char *default_uri, const char *ignore_csv,
                      const char *scheme_csv)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (!slot || !slot->session)
        return;
    if (mode == 0u) {
        webkit_network_session_set_proxy_settings(
            slot->session, WEBKIT_NETWORK_PROXY_MODE_DEFAULT, NULL);
        if (slot->fetch_session) {
            soup_session_set_proxy_resolver(slot->fetch_session,
                                            g_proxy_resolver_get_default());
        }
        return;
    }
    if (mode == 1u) {
        webkit_network_session_set_proxy_settings(
            slot->session, WEBKIT_NETWORK_PROXY_MODE_NO_PROXY, NULL);
        if (slot->fetch_session)
            soup_session_set_proxy_resolver(slot->fetch_session, NULL);
        return;
    }
    if (mode == 2u) {
        const char *def = (default_uri && default_uri[0]) ? default_uri : NULL;
        gchar **ignore_hosts = NULL;
        WebKitNetworkProxySettings *ps;
        GProxyResolver *pr = NULL;
        gsize i;

        if (ignore_csv && ignore_csv[0]) {
            ignore_hosts = g_strsplit(ignore_csv, ",", -1);
            for (i = 0; ignore_hosts[i]; ++i)
                g_strstrip(ignore_hosts[i]);
        }
        ps = webkit_network_proxy_settings_new(
            def, (const gchar *const *)ignore_hosts);
        if (slot->fetch_session)
            pr = g_simple_proxy_resolver_new(def, ignore_hosts);
        if (ps || pr) {
            if (scheme_csv && scheme_csv[0]) {
                gchar **entries = g_strsplit(scheme_csv, ",", -1);
                for (i = 0; entries[i]; ++i) {
                    gchar *eq = strchr(entries[i], '=');
                    if (eq) {
                        *eq = '\0';
                        g_strstrip(entries[i]);
                        g_strstrip(eq + 1);
                        if (entries[i][0] && eq[1]) {
                            if (ps) {
                                webkit_network_proxy_settings_add_proxy_for_scheme(
                                    ps, entries[i], eq + 1);
                            }
                            if (pr) {
                                g_simple_proxy_resolver_set_uri_proxy(
                                    G_SIMPLE_PROXY_RESOLVER(pr), entries[i], eq + 1);
                            }
                        }
                    }
                }
                g_strfreev(entries);
            }
            if (ps) {
                webkit_network_session_set_proxy_settings(
                    slot->session, WEBKIT_NETWORK_PROXY_MODE_CUSTOM, ps);
                webkit_network_proxy_settings_free(ps);
            }
            if (pr) {
                soup_session_set_proxy_resolver(slot->fetch_session, pr);
                g_object_unref(pr);
            }
        }
        if (ignore_hosts)
            g_strfreev(ignore_hosts);
    }
}

void
impl_engine_set_itp(EngineRuntime *rt, uint64_t vid, uint32_t enabled)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (!slot || !slot->session)
        return;
    webkit_network_session_set_itp_enabled(slot->session, enabled ? TRUE : FALSE);
}

uint32_t
impl_engine_allow_tls_cert_file(EngineRuntime *rt, uint64_t vid,
                                const char *cert_path, const char *host)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    GTlsCertificate *cert;
    if (!slot || !slot->session || !cert_path || !cert_path[0] || !host || !host[0])
        return 0;
    cert = g_tls_certificate_new_from_file(cert_path, NULL);
    if (!cert)
        return 0;
    webkit_network_session_allow_tls_certificate_for_host(slot->session, cert, host);
    g_object_unref(cert);
    return 1u;
}

uint32_t
impl_engine_get_tls_info(EngineRuntime *rt, uint64_t vid, uint32_t *out_err)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    GTlsCertificate *cert = NULL;
    GTlsCertificateFlags err = 0;
    gboolean ok;

    if (out_err)
        *out_err = 0;
    if (!slot || !slot->view)
        return 0;

    ok = webkit_web_view_get_tls_info(slot->view, &cert, &err);
    g_clear_object(&slot->cert);
    if (ok && cert)
        slot->cert = g_object_ref(cert);
    if (out_err)
        *out_err = (uint32_t)err;
    return ok ? 1u : 0u;
}

const char *
impl_engine_get_tls_pem(EngineRuntime *rt, uint64_t vid)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    GTlsCertificate *cert;
    gchar *pem = NULL;

    if (!slot)
        return "";
    cert = slot->failedcert ? slot->failedcert : slot->cert;
    if (!cert)
        return "";

    g_object_get(cert, "certificate-pem", &pem, NULL);
    g_free(slot->tls_pem);
    slot->tls_pem = pem;
    return slot->tls_pem ? slot->tls_pem : "";
}

void
impl_engine_clear_failed_cert(EngineRuntime *rt, uint64_t vid)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    if (slot)
        g_clear_object(&slot->failedcert);
}

void
impl_engine_policy_respond(EngineRuntime *rt, uint64_t decision_id,
                           uint32_t use_decision)
{
    guint i;
    if (!rt || decision_id == 0)
        return;
    for (i = 0; i < rt->policies->len; ++i) {
        PendingPolicy *p = &g_array_index(rt->policies, PendingPolicy, i);
        if (p->id == decision_id) {
            WebKitPolicyDecision *d = p->decision;
            g_array_remove_index_fast(rt->policies, i);
            if (d) {
                if (use_decision)
                    webkit_policy_decision_use(d);
                else
                    webkit_policy_decision_ignore(d);
                g_object_unref(d);
            }
            return;
        }
    }
}

void
impl_engine_permission_respond(EngineRuntime *rt, uint64_t perm_id, uint32_t allow)
{
    guint i;
    if (!rt || perm_id == 0)
        return;
    for (i = 0; i < rt->perms->len; ++i) {
        PendingPerm *p = &g_array_index(rt->perms, PendingPerm, i);
        if (p->id == perm_id) {
            WebKitPermissionRequest *r = p->request;
            g_array_remove_index_fast(rt->perms, i);
            if (r) {
                if (allow)
                    webkit_permission_request_allow(r);
                else
                    webkit_permission_request_deny(r);
                g_object_unref(r);
            }
            return;
        }
    }
}
