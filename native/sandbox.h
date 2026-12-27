#ifndef SANDBOX_H
#define SANDBOX_H

#include <stddef.h>
#include <stdint.h>

#define SANDBOX_ABI_VERSION 1u

#define SANDBOX_CAP_NS       (1u << 0)
#define SANDBOX_CAP_NETNS    (1u << 1)
#define SANDBOX_CAP_SECCOMP  (1u << 2)
#define SANDBOX_CAP_LANDLOCK (1u << 3)

#define SANDBOX_SECCOMP_OFF     0u
#define SANDBOX_SECCOMP_BROWSER 1u
#define SANDBOX_SECCOMP_STRICT  2u

/* Pluggable sandbox backend vtable exported by libsandbox_<name>.so. */
typedef struct SandboxVtable {
    uint32_t abi_version;
    const char *(*name)(void);
    uint32_t (*capabilities)(void);
    int32_t (*spawn_spec)(const char *spec_json, char *err_buf, size_t err_len);
    int32_t (*restrict_self)(const char *spec_json, char *err_buf, size_t err_len);
} SandboxVtable;

const SandboxVtable *sandbox_impl_vtable(void);

/* Plugin loader, external spec runner, Landlock, seccomp, and fd-passing spawn facade. */
int32_t sandbox_plugin_spawn(const char *plugin_name, const char *spec_json,
                             char *err_buf, size_t err_len);
int32_t sandbox_plugin_restrict(const char *plugin_name, const char *spec_json,
                                char *err_buf, size_t err_len);
int32_t sandbox_run_cmd_spec(const char *cmd_path, const char *spec_json,
                             char *err_buf, size_t err_len);
int32_t sandbox_landlock_restrict(const char *ro_paths_nl, const char *rw_paths_nl,
                                  uint64_t max_mem_mb, uint64_t max_pids,
                                  char *err_buf, size_t err_len);
int32_t sandbox_seccomp_make_fd(uint32_t profile, char *err_buf, size_t err_len);
int32_t sandbox_seccomp_apply_self(uint32_t profile, char *err_buf, size_t err_len);
int32_t sandbox_spawn_with_fd(const char *exe, const char *argv_nl,
                              const char *env_nl, int32_t pass_fd,
                              char *err_buf, size_t err_len);

#endif
