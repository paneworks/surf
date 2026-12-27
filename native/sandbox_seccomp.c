#define _GNU_SOURCE

#include "sandbox.h"

#include <errno.h>
#include <seccomp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

static const char *const k_browser_deny[] = {
    "ptrace",
    "kexec_load",
    "kexec_file_load",
    "reboot",
    "swapon",
    "swapoff",
    "init_module",
    "finit_module",
    "delete_module",
    "acct",
    "mount",
    "umount2",
    "pivot_root",
    "chroot",
    "settimeofday",
    "clock_settime",
    "clock_adjtime",
    "adjtimex",
    "sethostname",
    "setdomainname",
    "syslog",
    "vhangup",
    "open_by_handle_at",
    "bpf",
    "perf_event_open",
    "userfaultfd",
    "io_uring_setup",
    "keyctl",
    "add_key",
    "request_key",
    "process_vm_readv",
    "process_vm_writev",
};

static const char *const k_strict_extra_deny[] = {
    "unshare",
    "setns",
    "personality",
    "quotactl",
    "nfsservctl",
    "lookup_dcookie",
};

static void
sc_set_err(char *buf, size_t len, const char *fmt, ...)
{
    va_list ap;
    if (!buf || len == 0)
        return;
    if (!fmt) {
        buf[0] = '\0';
        return;
    }
    va_start(ap, fmt);
    vsnprintf(buf, len, fmt, ap);
    va_end(ap);
}

static int
add_deny_list(scmp_filter_ctx ctx, const char *const *names, size_t count,
              char *err_buf, size_t err_len)
{
    size_t i;
    for (i = 0; i < count; ++i) {
        int nr = seccomp_syscall_resolve_name(names[i]);
        if (nr == __NR_SCMP_ERROR)
            continue;
        {
            int rc = seccomp_rule_add(ctx, SCMP_ACT_ERRNO(EPERM), nr, 0);
            if (rc < 0) {
                sc_set_err(err_buf, err_len, "seccomp_rule_add(%s) failed: %s",
                           names[i], strerror(-rc));
                return rc;
            }
        }
    }
    return 0;
}

/* Build a libseccomp allow-default filter for profile 1 (browser) or 2 (strict). */
static scmp_filter_ctx
build_seccomp_ctx(uint32_t profile, char *err_buf, size_t err_len, int *out_rc)
{
    scmp_filter_ctx ctx;
    int rc;

    if (profile != SANDBOX_SECCOMP_BROWSER && profile != SANDBOX_SECCOMP_STRICT) {
        sc_set_err(err_buf, err_len, "invalid seccomp profile %u", profile);
        *out_rc = -EINVAL;
        return NULL;
    }

    ctx = seccomp_init(SCMP_ACT_ALLOW);
    if (!ctx) {
        sc_set_err(err_buf, err_len, "seccomp_init failed");
        *out_rc = -ENOMEM;
        return NULL;
    }

    rc = add_deny_list(ctx, k_browser_deny,
                       sizeof(k_browser_deny) / sizeof(k_browser_deny[0]),
                       err_buf, err_len);
    if (rc == 0 && profile >= SANDBOX_SECCOMP_STRICT) {
        rc = add_deny_list(ctx, k_strict_extra_deny,
                           sizeof(k_strict_extra_deny) / sizeof(k_strict_extra_deny[0]),
                           err_buf, err_len);
    }
    if (rc < 0) {
        seccomp_release(ctx);
        *out_rc = rc;
        return NULL;
    }
    *out_rc = 0;
    return ctx;
}

/* Export compiled BPF bytecode to an inheritable memfd or pipe fd. */
int32_t
sandbox_seccomp_make_fd(uint32_t profile, char *err_buf, size_t err_len)
{
    int rc = 0;
    scmp_filter_ctx ctx;
    int fd = -1;

    sc_set_err(err_buf, err_len, NULL);
    ctx = build_seccomp_ctx(profile, err_buf, err_len, &rc);
    if (!ctx)
        return (int32_t)rc;

#ifdef SYS_memfd_create
    fd = (int)syscall(SYS_memfd_create, "surf-seccomp", 0u);
#endif
    if (fd >= 0) {
        rc = seccomp_export_bpf(ctx, fd);
        seccomp_release(ctx);
        if (rc < 0) {
            close(fd);
            sc_set_err(err_buf, err_len, "seccomp_export_bpf failed: %s", strerror(-rc));
            return (int32_t)rc;
        }
        if (lseek(fd, 0, SEEK_SET) < 0) {
            int e = errno;
            close(fd);
            sc_set_err(err_buf, err_len, "seccomp lseek failed: %s", strerror(e));
            return -e;
        }
        return (int32_t)fd;
    }

    {
        int p[2];
        if (pipe(p) < 0) {
            int e = errno;
            seccomp_release(ctx);
            sc_set_err(err_buf, err_len, "seccomp pipe failed: %s", strerror(e));
            return -e;
        }
        rc = seccomp_export_bpf(ctx, p[1]);
        close(p[1]);
        seccomp_release(ctx);
        if (rc < 0) {
            close(p[0]);
            sc_set_err(err_buf, err_len, "seccomp_export_bpf failed: %s", strerror(-rc));
            return (int32_t)rc;
        }
        return (int32_t)p[0];
    }
}

/* Load the seccomp BPF filter into the current process with PR_SET_NO_NEW_PRIVS. */
int32_t
sandbox_seccomp_apply_self(uint32_t profile, char *err_buf, size_t err_len)
{
    int rc = 0;
    scmp_filter_ctx ctx;

    sc_set_err(err_buf, err_len, NULL);
    if (profile == SANDBOX_SECCOMP_OFF)
        return 0;

    ctx = build_seccomp_ctx(profile, err_buf, err_len, &rc);
    if (!ctx)
        return (int32_t)rc;

    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) < 0) {
        int e = errno;
        seccomp_release(ctx);
        sc_set_err(err_buf, err_len, "prctl(NO_NEW_PRIVS) failed: %s", strerror(e));
        return -e;
    }

    rc = seccomp_load(ctx);
    seccomp_release(ctx);
    if (rc < 0) {
        sc_set_err(err_buf, err_len, "seccomp_load failed: %s", strerror(-rc));
        return (int32_t)rc;
    }
    return 0;
}
