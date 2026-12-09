#ifndef RADV_ENV_H
#define RADV_ENV_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

bool radv_resolve_self_dir(char *out, size_t out_len);
bool radv_file_exists_in_dir(const char *dir, const char *name);
bool radv_resolve_mesa_dir(const char *self_dir, char *out, size_t out_len);
bool radv_ensure_dir(const char *path);
const char *radv_resolve_base_cache_dir(char *fallback_buf, size_t buf_len);
void radv_write_runtime_icd_json(
    const char *dir,
    const char *driver_so,
    const char *api_version,
    const char *cache_dir
);

#ifdef __cplusplus
}
#endif

#endif
