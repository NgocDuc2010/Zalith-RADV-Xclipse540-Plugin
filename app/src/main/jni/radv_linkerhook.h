#ifndef RADV_LINKERHOOK_H
#define RADV_LINKERHOOK_H

#include <android/dlext.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void *(*radv_dlopen_ext_fn)(
    const char *filename,
    int flags,
    const android_dlextinfo *extinfo
);

typedef struct android_namespace_t *(*radv_get_exported_ns_fn)(const char *name);

void radv_hook_set_handles(
    void *driver_handle,
    void *dlopen_ext_fn,
    void *get_exported_ns_fn
);

void *android_dlopen_ext(
    const char *filename,
    int flags,
    const android_dlextinfo *extinfo
);

void *android_load_sphal_library(const char *filename, int flags);

uint64_t atrace_get_enabled_tags(void);

#ifdef __cplusplus
}
#endif

#endif
