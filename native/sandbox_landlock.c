#define _GNU_SOURCE
#include "sandbox.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifdef __linux__
#include <linux/landlock.h>
#endif

static void ll_err(char *buf, size_t len, const char *fmt, ...) {
    va_list ap;
    if (!buf || len == 0) return;
    if (!fmt) { buf[0] = '\0'; return; }
    va_start(ap, fmt);
    vsnprintf(buf, len, fmt, ap);
    va_end(ap);
}

static int apply_rlimit(int res, uint64_t val, char *err, size_t elen) {
    struct rlimit rl;
    rlim_t target;
    if (getrlimit(res, &rl) < 0) {
        int e = errno;
        ll_err(err, elen, "getrlimit(%d): %s", res, strerror(e));
        return -e;
    }
    target = (rlim_t)val;
    if (rl.rlim_max != RLIM_INFINITY && target > rl.rlim_max) target = rl.rlim_max;
    rl.rlim_cur = target;
    if (setrlimit(res, &rl) < 0) {
        int e = errno;
        ll_err(err, elen, "setrlimit(%d): %s", res, strerror(e));
        return -e;
    }
    return 0;
}

static int apply_nnp_fallback(const char *note, char *err, size_t elen) {
    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) < 0) {
        int e = errno;
        ll_err(err, elen, "prctl(NO_NEW_PRIVS): %s", strerror(e));
        return -e;
    }
    ll_err(err, elen, "%s", note);
    return 0;
}

#ifdef __NR_landlock_create_ruleset

static uint64_t handled_fs_for_abi(int abi) {
    uint64_t m = LANDLOCK_ACCESS_FS_EXECUTE | LANDLOCK_ACCESS_FS_WRITE_FILE
               | LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_READ_DIR
               | LANDLOCK_ACCESS_FS_REMOVE_DIR | LANDLOCK_ACCESS_FS_REMOVE_FILE
               | LANDLOCK_ACCESS_FS_MAKE_CHAR | LANDLOCK_ACCESS_FS_MAKE_DIR
               | LANDLOCK_ACCESS_FS_MAKE_REG | LANDLOCK_ACCESS_FS_MAKE_SOCK
               | LANDLOCK_ACCESS_FS_MAKE_FIFO | LANDLOCK_ACCESS_FS_MAKE_BLOCK
               | LANDLOCK_ACCESS_FS_MAKE_SYM;
#ifdef LANDLOCK_ACCESS_FS_REFER
    if (abi >= 2) m |= LANDLOCK_ACCESS_FS_REFER;
#endif
#ifdef LANDLOCK_ACCESS_FS_TRUNCATE
    if (abi >= 3) m |= LANDLOCK_ACCESS_FS_TRUNCATE;
#endif
#ifdef LANDLOCK_ACCESS_FS_IOCTL_DEV
    if (abi >= 5) m |= LANDLOCK_ACCESS_FS_IOCTL_DEV;
#endif
    return m;
}

static uint64_t file_rights_for_abi(int abi) {
    uint64_t m = LANDLOCK_ACCESS_FS_EXECUTE | LANDLOCK_ACCESS_FS_WRITE_FILE
               | LANDLOCK_ACCESS_FS_READ_FILE;
#ifdef LANDLOCK_ACCESS_FS_TRUNCATE
    if (abi >= 3) m |= LANDLOCK_ACCESS_FS_TRUNCATE;
#endif
#ifdef LANDLOCK_ACCESS_FS_IOCTL_DEV
    if (abi >= 5) m |= LANDLOCK_ACCESS_FS_IOCTL_DEV;
#endif
    return m;
}

/* Add a path-beneath rule for each existing newline-separated path. */
static int add_path_rules(int rs_fd, const char *paths_nl, uint64_t dir_rights,
                          uint64_t file_rights, char *err, size_t elen) {
    const char *p = paths_nl;
    while (p && *p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len > 0) {
            char *path = (char *)malloc(len + 1);
            int fd;
            if (!path) { ll_err(err, elen, "out of memory"); return -ENOMEM; }
            memcpy(path, p, len);
            path[len] = '\0';
            fd = open(path, O_PATH | O_CLOEXEC);
            free(path);
            if (fd >= 0) {
                struct stat st;
                struct landlock_path_beneath_attr attr;
                uint64_t allowed = dir_rights;
                if (fstat(fd, &st) == 0 && !S_ISDIR(st.st_mode)) allowed &= file_rights;
                if (allowed != 0) {
                    memset(&attr, 0, sizeof(attr));
                    attr.allowed_access = allowed;
                    attr.parent_fd = fd;
                    if (syscall(__NR_landlock_add_rule, rs_fd,
                                LANDLOCK_RULE_PATH_BENEATH, &attr, 0) < 0) {
                        int e = errno;
                        close(fd);
                        ll_err(err, elen, "landlock_add_rule: %s", strerror(e));
                        return -e;
                    }
                }
                close(fd);
            }
        }
        if (!nl) break;
        p = nl + 1;
    }
    return 0;
}

#endif

/* Enforce rlimits, Landlock FS ruleset, and PR_SET_NO_NEW_PRIVS in-process. */
int32_t sandbox_landlock_restrict(const char *ro_paths_nl, const char *rw_paths_nl,
                                  uint64_t max_mem_mb, uint64_t max_pids,
                                  char *err, size_t elen) {
    int rc;

    ll_err(err, elen, NULL);
    if (max_mem_mb > 0) {
        uint64_t bytes = (max_mem_mb > (UINT64_MAX / (1024ULL * 1024ULL)))
                         ? UINT64_MAX : (max_mem_mb * 1024ULL * 1024ULL);
        if ((rc = apply_rlimit(RLIMIT_AS, bytes, err, elen)) < 0) return (int32_t)rc;
    }
    if (max_pids > 0 && (rc = apply_rlimit(RLIMIT_NPROC, max_pids, err, elen)) < 0)
        return (int32_t)rc;

#ifdef __NR_landlock_create_ruleset
    {
        long abi = syscall(__NR_landlock_create_ruleset, NULL, 0,
                           LANDLOCK_CREATE_RULESET_VERSION);
        uint64_t handled, fmask, ro_rights;
        struct landlock_ruleset_attr attr;
        int rs_fd;

        if (abi < 0) {
            int e = errno;
            if (e == ENOSYS || e == EOPNOTSUPP)
                return (int32_t)apply_nnp_fallback("landlock unsupported; applied no_new_privs", err, elen);
            ll_err(err, elen, "landlock ABI query: %s", strerror(e));
            return -e;
        }

        handled = handled_fs_for_abi((int)abi);
        fmask = file_rights_for_abi((int)abi);
        ro_rights = (LANDLOCK_ACCESS_FS_EXECUTE | LANDLOCK_ACCESS_FS_READ_FILE
                     | LANDLOCK_ACCESS_FS_READ_DIR) & handled;
        memset(&attr, 0, sizeof(attr));
        attr.handled_access_fs = handled;
        rs_fd = (int)syscall(__NR_landlock_create_ruleset, &attr, sizeof(attr), 0);
        if (rs_fd < 0) {
            int e = errno;
            ll_err(err, elen, "landlock_create_ruleset: %s", strerror(e));
            return -e;
        }

        rc = add_path_rules(rs_fd, ro_paths_nl, ro_rights, fmask, err, elen);
        if (rc == 0) rc = add_path_rules(rs_fd, rw_paths_nl, handled, fmask, err, elen);
        if (rc == 0 && prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) < 0) {
            rc = -errno;
            ll_err(err, elen, "prctl(NO_NEW_PRIVS): %s", strerror(-rc));
        }
        if (rc == 0 && syscall(__NR_landlock_restrict_self, rs_fd, 0) < 0) {
            rc = -errno;
            ll_err(err, elen, "landlock_restrict_self: %s", strerror(-rc));
        }
        close(rs_fd);
        return (int32_t)rc;
    }
#else
    (void)ro_paths_nl;
    (void)rw_paths_nl;
    return (int32_t)apply_nnp_fallback("landlock headers unavailable; applied no_new_privs", err, elen);
#endif
}
