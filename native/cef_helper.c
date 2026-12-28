#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "include/cef_api_hash.h"
#include "include/capi/cef_app_capi.h"
#include "include/capi/cef_command_line_capi.h"

typedef struct HelperApp {
    cef_app_t cef;
    int       refs;
} HelperApp;

static void CEF_CALLBACK h_add(cef_base_ref_counted_t *b) {
    __atomic_fetch_add(&((HelperApp *)b)->refs, 1, __ATOMIC_RELAXED);
}

static int CEF_CALLBACK h_rel(cef_base_ref_counted_t *b) {
    HelperApp *a = (HelperApp *)b;
    if (__atomic_sub_fetch(&a->refs, 1, __ATOMIC_ACQ_REL) == 0) { free(a); return 1; }
    return 0;
}

static int CEF_CALLBACK h_one(cef_base_ref_counted_t *b) {
    return __atomic_load_n(&((HelperApp *)b)->refs, __ATOMIC_ACQUIRE) == 1;
}

static int CEF_CALLBACK h_any(cef_base_ref_counted_t *b) {
    return __atomic_load_n(&((HelperApp *)b)->refs, __ATOMIC_ACQUIRE) > 0;
}

static void add_sw(cef_command_line_t *cmd, const char *k, const char *v) {
    cef_string_t sk, sv;
    memset(&sk, 0, sizeof(sk));
    cef_string_from_utf8(k, strlen(k), &sk);
    if (v) {
        memset(&sv, 0, sizeof(sv));
        cef_string_from_utf8(v, strlen(v), &sv);
        cmd->append_switch_with_value(cmd, &sk, &sv);
        cef_string_clear(&sv);
    } else {
        cmd->append_switch(cmd, &sk);
    }
    cef_string_clear(&sk);
}

static void CEF_CALLBACK h_before_cmdline(cef_app_t *self, const cef_string_t *ptype,
                                          cef_command_line_t *cmd) {
    (void)self; (void)ptype;
    if (cmd) {
        add_sw(cmd, "no-sandbox", NULL);
        add_sw(cmd, "disable-gpu-sandbox", NULL);
        add_sw(cmd, "autoplay-policy", "no-user-gesture-required");
        add_sw(cmd, "ozone-platform", "headless");
        add_sw(cmd, "disable-dev-shm-usage", NULL);
        add_sw(cmd, "password-store", "basic");
        add_sw(cmd, "use-mock-keychain", NULL);
        add_sw(cmd, "change-stack-guard-on-fork", "disable");
        add_sw(cmd, "disable-features", "OptimizationGuideOnDeviceModel,OnDeviceModelService");
        cmd->base.release(&cmd->base);
    }
}

int main(int argc, char **argv) {
    cef_main_args_t args = { argc, argv };
    HelperApp *app;

    cef_api_hash(CEF_API_VERSION, 0);
    app = (HelperApp *)calloc(1, sizeof(*app));
    if (!app) return 1;
    app->cef.base.size = sizeof(cef_app_t);
    app->cef.base.add_ref = h_add;
    app->cef.base.release = h_rel;
    app->cef.base.has_one_ref = h_one;
    app->cef.base.has_at_least_one_ref = h_any;
    app->cef.on_before_command_line_processing = h_before_cmdline;
    app->refs = 1;
    _exit(cef_execute_process(&args, &app->cef, NULL));
}
