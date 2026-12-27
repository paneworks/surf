#define _GNU_SOURCE
#include "sandbox.h"

#include <ctype.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

static int g_anchor = 0;
static void *g_handle = NULL;
static const SandboxVtable *g_vt = NULL;
static char g_loaded[64];

static void set_err(char *buf, size_t len, const char *fmt, ...) {
    va_list ap;
    if (!buf || !len) return;
    if (!fmt) { buf[0] = '\0'; return; }
    va_start(ap, fmt); vsnprintf(buf, len, fmt, ap); va_end(ap);
}

static int valid_name(const char *s) {
    size_t i;
    if (!s || !s[0]) return 0;
    for (i = 0; s[i]; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (i >= sizeof(g_loaded) - 1 || (!isalnum(c) && c != '_' && c != '-')) return 0;
    }
    return 1;
}

static void *open_in_dir(const char *dir, size_t dlen, const char *so) {
    char path[PATH_MAX];
    size_t slen = strlen(so);
    if (!dlen || dlen + 1 + slen + 1 > sizeof(path)) return NULL;
    memcpy(path, dir, dlen); path[dlen] = '/'; memcpy(path + dlen + 1, so, slen + 1);
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}

static void *open_colon_env(const char *env, const char *so) {
    const char *p = env;
    while (p && *p) {
        const char *sep = strchr(p, ':');
        size_t len = sep ? (size_t)(sep - p) : strlen(p);
        void *h = len ? open_in_dir(p, len, so) : NULL;
        if (h) return h;
        if (!sep) break;
        p = sep + 1;
    }
    return NULL;
}

static void *open_exe_lib(const char *so) {
    char exe[PATH_MAX], dir[PATH_MAX], *s;
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n <= 0) return NULL;
    exe[n] = '\0';
    if (!(s = strrchr(exe, '/'))) return NULL;
    *s = '\0';
    if (!(s = strrchr(exe, '/'))) return NULL;
    *s = '\0';
    if (snprintf(dir, sizeof(dir), "%s/lib/surf", exe) >= (int)sizeof(dir)) return NULL;
    return open_in_dir(dir, strlen(dir), so);
}

/* Resolve libsandbox_<name>.so and verify ABI v1 vtable. */
static const SandboxVtable *load_plugin(const char *name, char *err, size_t elen, int *out_e) {
    typedef const SandboxVtable *(*VtFn)(void);
    char so[96];
    void *h, *raw;
    Dl_info info;
    VtFn fn;
    const SandboxVtable *vt;

    if (!valid_name(name)) {
        set_err(err, elen, "invalid sandbox plugin '%s'", name ? name : "");
        *out_e = EINVAL; return NULL;
    }
    if (g_vt && strcmp(g_loaded, name) == 0) return g_vt;
    snprintf(so, sizeof(so), "libsandbox_%s.so", name);
    h = open_colon_env(getenv("SURF_SANDBOX_DIR"), so);
    if (!h) h = open_colon_env(getenv("SURF_ENGINE_DIR"), so);
    if (!h && dladdr(&g_anchor, &info) && info.dli_fname) {
        const char *sl = strrchr(info.dli_fname, '/');
        if (sl) h = open_in_dir(info.dli_fname, (size_t)(sl - info.dli_fname), so);
    }
    if (!h) h = open_exe_lib(so);
    if (!h) h = open_in_dir("native", 6, so);
    if (!h) h = dlopen(so, RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        const char *d = dlerror();
        set_err(err, elen, "failed to load %s: %s", so, d ? d : "not found");
        *out_e = ENOENT; return NULL;
    }
    dlerror();
    if (!(raw = dlsym(h, "sandbox_impl_vtable"))) {
        set_err(err, elen, "missing sandbox_impl_vtable in %s", so);
        dlclose(h); *out_e = ENOSYS; return NULL;
    }
    memcpy(&fn, &raw, sizeof(fn));
    vt = fn();
    if (!vt || vt->abi_version != SANDBOX_ABI_VERSION) {
        set_err(err, elen, "incompatible sandbox ABI in %s", so);
        dlclose(h); *out_e = EINVAL; return NULL;
    }
    if (g_handle) dlclose(g_handle);
    g_handle = h; g_vt = vt;
    snprintf(g_loaded, sizeof(g_loaded), "%s", name);
    return g_vt;
}

static int write_all(int fd, const char *data, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, data + off, len - off);
        if (n < 0) { if (errno == EINTR) continue; return -errno; }
        off += (size_t)n;
    }
    return 0;
}

static char **split_lines(const char *src, char **out_copy, size_t *out_n, int skip_empty) {
    size_t len, lines = 1, n = 0, i;
    char *copy, *p, **vec;

    *out_copy = NULL; *out_n = 0;
    if (!src || !src[0]) return NULL;
    len = strlen(src);
    if (!skip_empty && len > 0 && src[len - 1] == '\n') len--;
    if (!len) return NULL;
    for (i = 0; i < len; ++i) if (src[i] == '\n') lines++;
    copy = (char *)malloc(len + 1);
    vec = (char **)malloc((lines + 1) * sizeof(char *));
    if (!copy || !vec) { free(copy); free(vec); return NULL; }
    memcpy(copy, src, len); copy[len] = '\0';
    for (p = copy; ; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = '\0';
        if (!skip_empty || p[0] != '\0') vec[n++] = p;
        if (!nl) break;
        p = nl + 1;
    }
    vec[n] = NULL;
    *out_copy = copy; *out_n = n;
    return vec;
}

/* Fork and execvp with optional env overrides and inherited pass_fd. */
static int32_t fork_exec_fd(const char *exe, char *const argv[], char **envs, size_t envc,
                            int32_t pass_fd, char *err, size_t elen) {
    int errp[2], child_err = 0;
    pid_t pid;
    ssize_t r;

    if (pipe(errp) < 0) { int e = errno; set_err(err, elen, "pipe: %s", strerror(e)); return -e; }
    fcntl(errp[0], F_SETFD, FD_CLOEXEC); fcntl(errp[1], F_SETFD, FD_CLOEXEC);
    pid = fork();
    if (pid < 0) {
        int e = errno; close(errp[0]); close(errp[1]);
        set_err(err, elen, "fork: %s", strerror(e)); return -e;
    }
    if (pid == 0) {
        size_t i; int e;
        close(errp[0]);
        if (pass_fd >= 0) {
            int fl = fcntl((int)pass_fd, F_GETFD);
            if (fl >= 0) fcntl((int)pass_fd, F_SETFD, fl & ~FD_CLOEXEC);
        }
        for (i = 0; i < envc; ++i) {
            char *eq = strchr(envs[i], '=');
            if (eq && eq > envs[i]) { *eq = '\0'; setenv(envs[i], eq + 1, 1); }
        }
        execvp(exe, argv);
        e = errno; if (write(errp[1], &e, sizeof(e)) < 0) {}
        _exit(127);
    }
    close(errp[1]);
    do { r = read(errp[0], &child_err, sizeof(child_err)); } while (r < 0 && errno == EINTR);
    close(errp[0]);
    if (r == (ssize_t)sizeof(child_err)) {
        waitpid(pid, NULL, 0);
        set_err(err, elen, "exec '%s': %s", exe, strerror(child_err)); return -child_err;
    }
    return (int32_t)pid;
}

int32_t sandbox_plugin_spawn(const char *name, const char *spec, char *err, size_t elen) {
    int e = EINVAL;
    const SandboxVtable *vt;
    set_err(err, elen, NULL);
    if (!(vt = load_plugin(name, err, elen, &e))) return -e;
    if (!vt->spawn_spec) { set_err(err, elen, "plugin lacks spawn_spec"); return -ENOSYS; }
    return vt->spawn_spec(spec ? spec : "", err, elen);
}

int32_t sandbox_plugin_restrict(const char *name, const char *spec, char *err, size_t elen) {
    int e = EINVAL;
    const SandboxVtable *vt;
    set_err(err, elen, NULL);
    if (!(vt = load_plugin(name, err, elen, &e))) return -e;
    if (!vt->restrict_self) { set_err(err, elen, "plugin lacks restrict_self"); return -ENOSYS; }
    return vt->restrict_self(spec ? spec : "", err, elen);
}

int32_t sandbox_run_cmd_spec(const char *cmd, const char *spec, char *err, size_t elen) {
    const char *s = spec ? spec : "";
    size_t len = strlen(s);
    int fd = -1, rc;
    char fd_str[32], *argv[4];

    set_err(err, elen, NULL);
    if (!cmd || !cmd[0]) { set_err(err, elen, "empty cmd_path"); return -EINVAL; }
#ifdef SYS_memfd_create
    fd = (int)syscall(SYS_memfd_create, "surf-spec", 0u);
#endif
    if (fd >= 0) {
        rc = write_all(fd, s, len);
        if (rc < 0 || lseek(fd, 0, SEEK_SET) < 0) {
            int e = rc < 0 ? -rc : errno;
            close(fd); set_err(err, elen, "spec memfd: %s", strerror(e)); return -e;
        }
    } else {
        int p[2];
        if (pipe(p) < 0) { int e = errno; set_err(err, elen, "pipe: %s", strerror(e)); return -e; }
        rc = write_all(p[1], s, len); close(p[1]);
        if (rc < 0) { close(p[0]); set_err(err, elen, "write: %s", strerror(-rc)); return rc; }
        fd = p[0];
    }
    snprintf(fd_str, sizeof(fd_str), "%d", fd);
    argv[0] = (char *)cmd; argv[1] = (char *)"--spec-fd"; argv[2] = fd_str; argv[3] = NULL;
    rc = fork_exec_fd(cmd, argv, NULL, 0, (int32_t)fd, err, elen);
    close(fd);
    return (int32_t)rc;
}

int32_t sandbox_spawn_with_fd(const char *exe, const char *argv_nl, const char *env_nl,
                              int32_t pass_fd, char *err, size_t elen) {
    char *acopy = NULL, *ecopy = NULL, **argv, **envs, *fb[2];
    size_t argc = 0, envc = 0;
    int32_t rc;

    set_err(err, elen, NULL);
    if (!exe || !exe[0]) { set_err(err, elen, "empty exe"); return -EINVAL; }
    argv = split_lines(argv_nl, &acopy, &argc, 0);
    if (!argv || !argc) { free(argv); free(acopy); acopy = NULL; fb[0] = (char *)exe; fb[1] = NULL; argv = fb; }
    envs = split_lines(env_nl, &ecopy, &envc, 1);
    rc = fork_exec_fd(exe, argv, envs, envc, pass_fd, err, elen);
    if (pass_fd >= 0) close(pass_fd);
    if (argv != fb) free(argv);
    free(acopy); free(envs); free(ecopy);
    return rc;
}
