#include "wpe_internal.h"

#include <string.h>

#define WPE_FETCH_MAX_BYTES (2u * 1024u * 1024u)
#define WPE_FETCH_TIMEOUT_S 8u
#define WPE_CONTENT_WORLD   "surf-internal"
#define WPE_FETCH_HANDLER   "surfFetchCss"

typedef struct FetchCtx {
    SoupMessage              *msg;
    WebKitScriptMessageReply *reply;
    gboolean                  as_b64;
} FetchCtx;

static gboolean
is_http_url(const char *u)
{
    return u && (g_ascii_strncasecmp(u, "http://", 7) == 0 ||
                 g_ascii_strncasecmp(u, "https://", 8) == 0);
}

/* Async libsoup response completion */

static void
on_fetch_done(GObject *source, GAsyncResult *res, gpointer user_data)
{
    FetchCtx *ctx = (FetchCtx *)user_data;
    GError *err = NULL;
    GBytes *bytes;
    guint status;
    gsize len = 0;
    const void *data;
    gchar *out = NULL;
    JSCContext *jctx;
    JSCValue *jv;

    bytes = soup_session_send_and_read_finish(SOUP_SESSION(source), res, &err);
    if (!bytes) {
        if (!g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
            webkit_script_message_reply_return_error_message(
                ctx->reply, err ? err->message : "fetch failed");
        }
        g_clear_error(&err);
        goto cleanup;
    }

    status = soup_message_get_status(ctx->msg);
    if (status < 200u || status >= 300u) {
        webkit_script_message_reply_return_error_message(ctx->reply, "http error");
        g_bytes_unref(bytes);
        goto cleanup;
    }

    data = g_bytes_get_data(bytes, &len);
    if (len > WPE_FETCH_MAX_BYTES) {
        webkit_script_message_reply_return_error_message(ctx->reply, "response too large");
        g_bytes_unref(bytes);
        goto cleanup;
    }

    if (ctx->as_b64) {
        SoupMessageHeaders *hdrs = soup_message_get_response_headers(ctx->msg);
        const char *mime = hdrs ? soup_message_headers_get_content_type(hdrs, NULL) : NULL;
        gchar *b64 = g_base64_encode(
            data ? (const guchar *)data : (const guchar *)"", len);
        out = g_strdup_printf("data:%s;base64,%s",
                              (mime && mime[0]) ? mime : "application/octet-stream",
                              b64);
        g_free(b64);
    } else if (len == 0) {
        out = g_strdup("");
    } else if (g_utf8_validate((const gchar *)data, (gssize)len, NULL)) {
        out = g_strndup((const gchar *)data, len);
    } else {
        out = g_utf8_make_valid((const gchar *)data, (gssize)len);
    }
    g_bytes_unref(bytes);

    jctx = jsc_context_new();
    jv = jsc_value_new_string(jctx, out ? out : "");
    webkit_script_message_reply_return_value(ctx->reply, jv);
    g_object_unref(jv);
    g_object_unref(jctx);
    g_free(out);

cleanup:
    g_object_unref(ctx->msg);
    webkit_script_message_reply_unref(ctx->reply);
    g_free(ctx);
}

/* Script message handler for CORS-free CSS and asset fetching */

static gboolean
on_fetch_css_message(WebKitUserContentManager *ucm, JSCValue *val,
                     WebKitScriptMessageReply *reply, gpointer user_data)
{
    ViewSlot *slot = (ViewSlot *)user_data;
    gchar *raw;
    const char *url;
    gboolean as_b64 = FALSE;
    SoupMessage *msg;
    FetchCtx *ctx;
    (void)ucm;

    if (!slot || !slot->fetch_session) {
        webkit_script_message_reply_return_error_message(reply, "fetcher unavailable");
        return TRUE;
    }
    if (!val || !jsc_value_is_string(val)) {
        webkit_script_message_reply_return_error_message(reply, "url must be a string");
        return TRUE;
    }
    raw = jsc_value_to_string(val);
    url = raw;
    if (raw && g_str_has_prefix(raw, "b64:")) {
        as_b64 = TRUE;
        url = raw + 4;
    }
    if (!is_http_url(url)) {
        g_free(raw);
        webkit_script_message_reply_return_error_message(reply, "unsupported url scheme");
        return TRUE;
    }
    msg = soup_message_new("GET", url);
    g_free(raw);
    if (!msg) {
        webkit_script_message_reply_return_error_message(reply, "invalid url");
        return TRUE;
    }
    if (slot->view) {
        const char *ua = webkit_settings_get_user_agent(
            webkit_web_view_get_settings(slot->view));
        if (ua && ua[0]) {
            soup_message_headers_replace(
                soup_message_get_request_headers(msg), "User-Agent", ua);
        }
    }
    ctx = g_new0(FetchCtx, 1);
    ctx->msg = msg;
    ctx->reply = webkit_script_message_reply_ref(reply);
    ctx->as_b64 = as_b64;
    soup_session_send_and_read_async(
        slot->fetch_session, msg, G_PRIORITY_DEFAULT,
        slot->fetch_cancel, on_fetch_done, ctx);
    return TRUE;
}

/* Content bridge lifecycle */

void
wpe_content_attach(ViewSlot *slot)
{
    WebKitUserContentManager *ucm;
    if (!slot || !slot->view)
        return;

    slot->fetch_session = soup_session_new();
    soup_session_set_timeout(slot->fetch_session, WPE_FETCH_TIMEOUT_S);
    slot->fetch_cancel = g_cancellable_new();

    ucm = webkit_web_view_get_user_content_manager(slot->view);
    if (ucm && webkit_user_content_manager_register_script_message_handler_with_reply(
                   ucm, WPE_FETCH_HANDLER, WPE_CONTENT_WORLD)) {
        slot->has_content_handler = 1u;
        g_signal_connect(
            G_OBJECT(ucm),
            "script-message-with-reply-received::" WPE_FETCH_HANDLER,
            G_CALLBACK(on_fetch_css_message), slot);
    }
}

void
wpe_content_detach(ViewSlot *slot)
{
    if (!slot)
        return;
    if (slot->has_content_handler && slot->view) {
        WebKitUserContentManager *ucm = webkit_web_view_get_user_content_manager(slot->view);
        if (ucm) {
            g_signal_handlers_disconnect_by_data(ucm, slot);
            webkit_user_content_manager_unregister_script_message_handler(
                ucm, WPE_FETCH_HANDLER, WPE_CONTENT_WORLD);
        }
        slot->has_content_handler = 0u;
    }
    if (slot->fetch_cancel) {
        g_cancellable_cancel(slot->fetch_cancel);
        g_clear_object(&slot->fetch_cancel);
    }
    if (slot->fetch_session) {
        soup_session_abort(slot->fetch_session);
        g_clear_object(&slot->fetch_session);
    }
}

/* Content filter compilation and view attachment */

typedef struct FilterSaveCtx {
    EngineRuntime *rt;
    uint64_t       vid;
    char          *filter_id;
    GCancellable  *cancel;
} FilterSaveCtx;

static void
on_filter_saved(GObject *source, GAsyncResult *res, gpointer user_data)
{
    FilterSaveCtx *ctx = (FilterSaveCtx *)user_data;
    GError *err = NULL;
    WebKitUserContentFilter *filter;

    filter = webkit_user_content_filter_store_save_finish(
        WEBKIT_USER_CONTENT_FILTER_STORE(source), res, &err);
    g_clear_error(&err);
    if (filter) {
        if (!ctx->cancel || !g_cancellable_is_cancelled(ctx->cancel)) {
            ViewSlot *slot = rt_find_view(ctx->rt, ctx->vid);
            if (slot && slot->view) {
                WebKitUserContentManager *ucm =
                    webkit_web_view_get_user_content_manager(slot->view);
                if (ucm) {
                    webkit_user_content_manager_remove_filter_by_id(
                        ucm, ctx->filter_id);
                    webkit_user_content_manager_add_filter(ucm, filter);
                }
            }
        }
        webkit_user_content_filter_unref(filter);
    }
    g_clear_object(&ctx->cancel);
    g_free(ctx->filter_id);
    g_free(ctx);
}

void
impl_engine_view_set_content_filter(EngineRuntime *rt, uint64_t vid,
                                    const char *store_dir,
                                    const char *filter_id,
                                    const char *rules_json)
{
    ViewSlot *slot;
    GBytes *bytes;
    FilterSaveCtx *ctx;

    if (!rt || vid == 0 || !store_dir || !store_dir[0] ||
        !filter_id || !filter_id[0] || !rules_json || !rules_json[0])
        return;

    slot = rt_find_view(rt, vid);
    if (!slot || !slot->view)
        return;

    if (!rt->filter_store || !rt->filter_store_dir ||
        strcmp(rt->filter_store_dir, store_dir) != 0) {
        g_mkdir_with_parents(store_dir, 0700);
        g_clear_object(&rt->filter_store);
        g_free(rt->filter_store_dir);
        rt->filter_store_dir = g_strdup(store_dir);
        rt->filter_store = webkit_user_content_filter_store_new(store_dir);
    }
    if (!rt->filter_store)
        return;
    if (!rt->filter_cancel)
        rt->filter_cancel = g_cancellable_new();

    bytes = g_bytes_new(rules_json, strlen(rules_json));
    ctx = g_new0(FilterSaveCtx, 1);
    ctx->rt = rt;
    ctx->vid = vid;
    ctx->filter_id = g_strdup(filter_id);
    ctx->cancel = g_object_ref(rt->filter_cancel);

    webkit_user_content_filter_store_save(
        rt->filter_store, filter_id, bytes,
        rt->filter_cancel, on_filter_saved, ctx);
    g_bytes_unref(bytes);
}

void
impl_engine_view_clear_content_filters(EngineRuntime *rt, uint64_t vid)
{
    ViewSlot *slot = rt_find_view(rt, vid);
    WebKitUserContentManager *ucm;

    if (!slot || !slot->view)
        return;
    ucm = webkit_web_view_get_user_content_manager(slot->view);
    if (ucm)
        webkit_user_content_manager_remove_all_filters(ucm);
}
