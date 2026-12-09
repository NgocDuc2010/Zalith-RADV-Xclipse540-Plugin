#include "radv_linkerhook.h"

#include <android/log.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#define HOOK_TAG "RADV-LinkerHook"

static _Atomic(void *) g_driver_handle = NULL;
static _Atomic(void *) g_dlopen_ext = NULL;
static _Atomic(void *) g_get_exported_ns = NULL;

static bool is_vulkan_hal_target(const char *filename) {
    if (filename == NULL) return false;
    const char *slash = strrchr(filename, '/');
    const char *base = (slash != NULL) ? (slash + 1) : filename;
    size_t len = strlen(base);
    return len > 10 && strncmp(base, "vulkan.", 7) == 0 && strcmp(base + len - 3, ".so") == 0;
}

__attribute__((visibility("default"), used))
void radv_hook_set_handles(
    void *driver_handle,
    void *dlopen_ext_fn,
    void *get_exported_ns_fn
) {
    atomic_store_explicit(&g_driver_handle, driver_handle, memory_order_release);
    atomic_store_explicit(&g_dlopen_ext, dlopen_ext_fn, memory_order_release);
    atomic_store_explicit(&g_get_exported_ns, get_exported_ns_fn, memory_order_release);
}

__attribute__((visibility("default"), used))
void *android_dlopen_ext(
    const char *filename,
    int flags,
    const android_dlextinfo *extinfo
) {
    if (is_vulkan_hal_target(filename)) {
        void *handle = atomic_load_explicit(&g_driver_handle, memory_order_acquire);
        if (handle != NULL) {
            __android_log_print(
                ANDROID_LOG_INFO,
                HOOK_TAG,
                "Redirecting HAL %s -> libvulkan_radeon.so (%p)",
                filename,
                handle
            );
            return handle;
        }
    }

    radv_dlopen_ext_fn real_fn =
        (radv_dlopen_ext_fn)atomic_load_explicit(&g_dlopen_ext, memory_order_acquire);
    if (real_fn == NULL) return NULL;
    return real_fn(filename, flags, extinfo);
}

__attribute__((visibility("default"), used))
void *android_load_sphal_library(const char *filename, int flags) {
    if (is_vulkan_hal_target(filename)) {
        void *handle = atomic_load_explicit(&g_driver_handle, memory_order_acquire);
        if (handle != NULL) {
            __android_log_print(
                ANDROID_LOG_INFO,
                HOOK_TAG,
                "Redirecting sphal %s -> libvulkan_radeon.so (%p)",
                filename,
                handle
            );
            return handle;
        }
    }

    radv_get_exported_ns_fn get_ns =
        (radv_get_exported_ns_fn)atomic_load_explicit(&g_get_exported_ns, memory_order_acquire);
    radv_dlopen_ext_fn real_fn =
        (radv_dlopen_ext_fn)atomic_load_explicit(&g_dlopen_ext, memory_order_acquire);
    if (get_ns == NULL || real_fn == NULL) return NULL;

    static const char *kNamespaces[] = {"sphal", "vendor", "default"};
    struct android_namespace_t *ns = NULL;
    for (size_t i = 0; i < sizeof(kNamespaces) / sizeof(kNamespaces[0]); ++i) {
        ns = get_ns(kNamespaces[i]);
        if (ns != NULL) break;
    }

    android_dlextinfo extinfo;
    memset(&extinfo, 0, sizeof(extinfo));
    if (ns != NULL) {
        extinfo.flags = ANDROID_DLEXT_USE_NAMESPACE;
        extinfo.library_namespace = ns;
    }
    return real_fn(filename, flags, ns != NULL ? &extinfo : NULL);
}

__attribute__((visibility("default"), used))
uint64_t atrace_get_enabled_tags(void) {
    return 0;
}
