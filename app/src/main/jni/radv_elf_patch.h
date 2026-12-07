#ifndef RADV_ELF_PATCH_H
#define RADV_ELF_PATCH_H

#include <android/dlext.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Loads a unique, SONAME-patched copy of /system/lib64/libvulkan.so into `ns`
 * using memfd_create (API 29+) with automatic fallback to `cache_dir`.
 */
void *radv_dlopen_unique_libvulkan(
    struct android_namespace_t *ns,
    const char *cache_dir
);

#ifdef __cplusplus
}
#endif

#endif
