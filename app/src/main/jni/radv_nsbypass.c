#define _GNU_SOURCE
#include "radv_nsbypass.h"
#include "radv_elf_patch.h"

#include <android/api-level.h>
#include <android/dlext.h>
#include <android/log.h>
#include <dlfcn.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define NS_TAG "RADV-NSBypass"
#define SYSTEM_LIB64 "/system/lib64"
#define NS_TYPE_ISOLATED 1u
#define NS_TYPE_SHARED 2u

typedef void *(*loader_dlopen_t)(const char *filename, int flags, const void *caller);
typedef struct android_namespace_t *(*loader_create_ns_t)(
    const char *name,
    const char *ld_library_path,
    const char *default_library_path,
    uint64_t type,
    const char *permitted_when_isolated_path,
    struct android_namespace_t *parent,
    const void *caller
);
typedef bool (*loader_link_ns_t)(
    struct android_namespace_t *from,
    struct android_namespace_t *to,
    const char *shared_libs
);
typedef bool (*loader_link_ns_all_t)(
    struct android_namespace_t *from,
    struct android_namespace_t *to
);
typedef struct android_namespace_t *(*loader_get_exported_ns_t)(const char *name);
typedef void (*hook_set_handles_t)(void *driver_handle, void *dlopen_ext, void *get_ns);

static size_t get_page_size(void) {
    long ps = sysconf(_SC_PAGESIZE);
    return ps > 0 ? (size_t)ps : 4096u;
}

static void *align_page(void *ptr, size_t ps) {
    return (void *)((uintptr_t)ptr & ~(ps - 1u));
}

static loader_dlopen_t resolve_loader_dlopen(void) {
    void *direct = dlsym(RTLD_DEFAULT, "__loader_dlopen");
    if (direct != NULL) return (loader_dlopen_t)direct;

    void *libdl = dlopen("libdl.so", RTLD_LAZY | RTLD_NOLOAD);
    if (libdl != NULL) {
        direct = dlsym(libdl, "__loader_dlopen");
        dlclose(libdl);
        if (direct != NULL) return (loader_dlopen_t)direct;
    }

#if defined(__aarch64__)
    size_t ps = get_page_size();
    void *dlopen_addr = dlsym(RTLD_DEFAULT, "dlopen");
    if (dlopen_addr == NULL) dlopen_addr = (void *)&dlopen;
    void *cur_page = align_page(dlopen_addr, ps);
    if (mprotect(cur_page, ps, PROT_READ | PROT_EXEC) != 0) return NULL;

    const uint32_t *ins = (const uint32_t *)dlopen_addr;
    for (int i = 0; i < 16; ++i) {
        void *ins_page = align_page((void *)&ins[i], ps);
        if (ins_page != cur_page) {
            cur_page = ins_page;
            if (mprotect(cur_page, ps, PROT_READ | PROT_EXEC) != 0) return NULL;
        }
        uint32_t raw = ins[i];
        uint32_t op = raw >> 26;
        if (op == 0x25u || op == 0x05u) {
            int32_t imm26 = ((int32_t)(raw << 6)) >> 6;
            uintptr_t target = (uintptr_t)&ins[i] + (intptr_t)imm26 * 4;
            return (loader_dlopen_t)target;
        }
    }
#endif
    return NULL;
}

void *radv_ns_open_vulkan(
    const char *plugin_dir,
    const char *driver_name,
    const char *cache_dir
) {
    if (plugin_dir == NULL || driver_name == NULL || android_get_device_api_level() < 28) {
        return NULL;
    }

    loader_dlopen_t loader_dlopen = resolve_loader_dlopen();
    if (loader_dlopen == NULL) {
        __android_log_print(ANDROID_LOG_ERROR, NS_TAG, "Unable to resolve __loader_dlopen");
        return NULL;
    }

    void *ld_android = loader_dlopen("ld-android.so", RTLD_LAZY, (void *)&dlopen);
    void *libdl_android = loader_dlopen("libdl_android.so", RTLD_LAZY, (void *)&dlopen);
    if (ld_android == NULL && libdl_android == NULL) return NULL;

    loader_create_ns_t create_ns = (loader_create_ns_t)(
        (libdl_android ? dlsym(libdl_android, "__loader_android_create_namespace") : NULL)
    );
    if (create_ns == NULL && ld_android != NULL) {
        create_ns = (loader_create_ns_t)dlsym(ld_android, "__loader_android_create_namespace");
    }

    loader_link_ns_t link_ns = (loader_link_ns_t)(
        (ld_android ? dlsym(ld_android, "__loader_android_link_namespaces") : NULL)
    );
    if (link_ns == NULL && libdl_android != NULL) {
        link_ns = (loader_link_ns_t)dlsym(libdl_android, "__loader_android_link_namespaces");
    }

    loader_link_ns_all_t link_ns_all = (loader_link_ns_all_t)(
        (ld_android ? dlsym(ld_android, "__loader_android_link_namespaces_all_libs") : NULL)
    );
    if (link_ns_all == NULL && libdl_android != NULL) {
        link_ns_all = (loader_link_ns_all_t)dlsym(libdl_android, "__loader_android_link_namespaces_all_libs");
    }
    loader_get_exported_ns_t get_exported_ns = (loader_get_exported_ns_t)(
        (libdl_android ? dlsym(libdl_android, "__loader_android_get_exported_namespace") : NULL)
    );
    if (get_exported_ns == NULL && ld_android != NULL) {
        get_exported_ns = (loader_get_exported_ns_t)dlsym(ld_android, "__loader_android_get_exported_namespace");
    }

    if (ld_android != NULL) dlclose(ld_android);
    if (libdl_android != NULL) dlclose(libdl_android);

    if (create_ns == NULL || link_ns == NULL || get_exported_ns == NULL) {
        __android_log_print(ANDROID_LOG_ERROR, NS_TAG, "Missing Android linker namespace APIs");
        return NULL;
    }

    void *real_dlopen_ext = dlsym(RTLD_DEFAULT, "android_dlopen_ext");
    if (real_dlopen_ext == NULL) real_dlopen_ext = (void *)&android_dlopen_ext;

    char search_path[PATH_MAX];
    int n = snprintf(
        search_path,
        sizeof(search_path),
        "%s:%s:/apex/com.android.runtime/lib64/bionic:/vendor/lib64:/system_ext/lib64",
        plugin_dir,
        SYSTEM_LIB64
    );
    if (n < 0 || (size_t)n >= sizeof(search_path)) return NULL;

    struct android_namespace_t *ns = create_ns(
        "radv_xclipse_ns",
        search_path,
        search_path,
        NS_TYPE_ISOLATED | NS_TYPE_SHARED,
        "/system/:/data/:/vendor/:/apex/:/system_ext/",
        NULL,
        (void *)&dlopen
    );
    if (ns == NULL) return NULL;

    bool linked_all = false;
    if (link_ns_all != NULL) {
        struct android_namespace_t *default_copy = create_ns(
            "radv_default_copy", NULL, NULL, NS_TYPE_SHARED, NULL, NULL, (void *)&dlopen
        );
        if (default_copy != NULL) linked_all = link_ns_all(ns, default_copy);
    }
    link_ns(
        ns,
        NULL,
        linked_all
            ? "ld-android.so:libnativeloader.so:libnativeloader_lazy.so:libdl_android.so"
            : "libc.so:libm.so:libdl.so:liblog.so:libhardware.so:libnativewindow.so:libsync.so:"
              "ld-android.so:libnativeloader.so:libnativeloader_lazy.so:libdl_android.so"
    );

    android_dlextinfo ns_ext;
    memset(&ns_ext, 0, sizeof(ns_ext));
    ns_ext.flags = ANDROID_DLEXT_USE_NAMESPACE;
    ns_ext.library_namespace = ns;

    void *hook = android_dlopen_ext("libradv_linkerhook.so", RTLD_GLOBAL | RTLD_NOW | RTLD_NODELETE, &ns_ext);
    if (hook == NULL) {
        __android_log_print(ANDROID_LOG_ERROR, NS_TAG, "Failed to load libradv_linkerhook.so: %s", dlerror());
        return NULL;
    }

    void *driver = android_dlopen_ext(driver_name, RTLD_LOCAL | RTLD_NOW | RTLD_NODELETE, &ns_ext);
    if (driver == NULL) {
        __android_log_print(ANDROID_LOG_ERROR, NS_TAG, "Failed to load %s: %s", driver_name, dlerror());
        dlclose(hook);
        return NULL;
    }
    if (dlsym(driver, "HMI") == NULL) {
        __android_log_print(ANDROID_LOG_ERROR, NS_TAG, "%s missing Android Vulkan HAL HMI symbol", driver_name);
        dlclose(driver);
        dlclose(hook);
        return NULL;
    }

    hook_set_handles_t set_handles = (hook_set_handles_t)dlsym(hook, "radv_hook_set_handles");
    if (set_handles == NULL) {
        dlclose(driver);
        dlclose(hook);
        return NULL;
    }
    set_handles(driver, real_dlopen_ext, (void *)get_exported_ns);

    void *vk = radv_dlopen_unique_libvulkan(ns, cache_dir);
    if (vk == NULL || dlsym(vk, "vkGetInstanceProcAddr") == NULL) {
        __android_log_print(ANDROID_LOG_ERROR, NS_TAG, "Hooked libvulkan.so load failed");
        set_handles(NULL, real_dlopen_ext, (void *)get_exported_ns);
        if (vk != NULL) dlclose(vk);
        dlclose(driver);
        dlclose(hook);
        return NULL;
    }
    return vk;
}
