#define _GNU_SOURCE
#include "radv_nsbypass.h"

#include <android/log.h>
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define BRIDGE_TAG "RADV-Xclipse540"
#define RADV_DRIVER_SO "libvulkan_radeon.so"
#define RADV_API_VERSION "1.4.368"

typedef void *(*glx_get_proc_t)(const char *proc_name);

static pthread_once_t g_boot_once = PTHREAD_ONCE_INIT;
static pthread_once_t g_glx_once = PTHREAD_ONCE_INIT;
static glx_get_proc_t g_real_glx_get_proc = NULL;
static char g_self_dir[PATH_MAX] = {0};
static char g_mesa_dir[PATH_MAX] = {0};

static bool extract_dir_from_path(const char *file_path, char *out, size_t out_len) {
    if (file_path == NULL) return false;
    const char *slash = strrchr(file_path, '/');
    if (slash == NULL || slash == file_path) return false;
    size_t dir_len = (size_t)(slash - file_path);
    if (dir_len + 1u > out_len) return false;
    memcpy(out, file_path, dir_len);
    out[dir_len] = '\0';
    return true;
}

static bool resolve_self_dir(char *out, size_t out_len) {
    Dl_info info;
    if (dladdr((void *)&resolve_self_dir, &info) == 0) return false;
    return extract_dir_from_path(info.dli_fname, out, out_len);
}

static bool file_exists_in_dir(const char *dir, const char *name) {
    if (dir == NULL || dir[0] == '\0') return false;
    char path[PATH_MAX];
    int n = snprintf(path, sizeof(path), "%s/%s", dir, name);
    return n > 0 && (size_t)n < sizeof(path) && access(path, R_OK) == 0;
}

static bool resolve_mesa_dir(char *out, size_t out_len) {
    if (file_exists_in_dir(g_self_dir, "libzink_dri.so")) {
        int n = snprintf(out, out_len, "%s", g_self_dir);
        return n > 0 && (size_t)n < out_len;
    }
    const char *host_dir = getenv("POJAV_NATIVEDIR");
    if (file_exists_in_dir(host_dir, "libzink_dri.so") ||
        file_exists_in_dir(host_dir, "libEGL_mesa.so")) {
        int n = snprintf(out, out_len, "%s", host_dir);
        return n > 0 && (size_t)n < out_len;
    }
    void *egl = dlopen("libEGL_mesa.so", RTLD_LOCAL | RTLD_NOW);
    if (egl != NULL) {
        void *sym = dlsym(egl, "eglGetDisplay");
        Dl_info info;
        bool ok = (sym != NULL && dladdr(sym, &info) != 0 &&
                   extract_dir_from_path(info.dli_fname, out, out_len));
        dlclose(egl);
        if (ok) return true;
    }
    return false;
}

static bool ensure_dir(const char *path) {
    if (path == NULL || path[0] == '\0') return false;
    if (mkdir(path, 0755) == 0 || errno == EEXIST) return true;
    return false;
}

static const char *resolve_base_cache_dir(void) {
    const char *dir = getenv("TMPDIR");
    if (dir != NULL && dir[0] != '\0') return dir;
    dir = getenv("MESA_SHADER_CACHE_DIR");
    if (dir != NULL && dir[0] != '\0') return dir;
    dir = getenv("MESA_GLSL_CACHE_DIR");
    if (dir != NULL && dir[0] != '\0') return dir;
    return "/data/local/tmp";
}

static void write_runtime_icd_json(const char *dir, const char *cache_dir) {
    if (dir == NULL || !ensure_dir(cache_dir)) return;
    char icd_path[PATH_MAX];
    int n = snprintf(icd_path, sizeof(icd_path), "%s/radv_icd.aarch64.json", cache_dir);
    if (n < 0 || (size_t)n >= sizeof(icd_path)) return;

    FILE *fp = fopen(icd_path, "wbe");
    if (fp == NULL) {
        __android_log_print(ANDROID_LOG_WARN, BRIDGE_TAG, "Cannot write ICD manifest to %s", icd_path);
        return;
    }
    fprintf(
        fp,
        "{\n"
        "    \"file_format_version\": \"1.0.0\",\n"
        "    \"ICD\": {\n"
        "        \"library_path\": \"%s/%s\",\n"
        "        \"api_version\": \"%s\"\n"
        "    }\n"
        "}\n",
        dir,
        RADV_DRIVER_SO,
        RADV_API_VERSION
    );
    fclose(fp);

    setenv("VK_ICD_FILENAMES", icd_path, 1);
    setenv("VK_DRIVER_FILES", icd_path, 1);
}

static void init_real_glxshim(void) {
    if (g_self_dir[0] == '\0') resolve_self_dir(g_self_dir, sizeof(g_self_dir));
    if (g_mesa_dir[0] == '\0') resolve_mesa_dir(g_mesa_dir, sizeof(g_mesa_dir));

    void *handle = NULL;
    const char *dirs[2] = { g_mesa_dir, g_self_dir };
    for (size_t i = 0; i < 2 && handle == NULL; ++i) {
        if (dirs[i][0] == '\0') continue;
        char path[PATH_MAX];
        int n = snprintf(path, sizeof(path), "%s/libglxshim.so", dirs[i]);
        if (n > 0 && (size_t)n < sizeof(path) && access(path, R_OK) == 0) {
            handle = dlopen(path, RTLD_LOCAL | RTLD_NOW);
        }
    }
    if (handle == NULL) {
        handle = dlopen("libglxshim.so", RTLD_LOCAL | RTLD_NOW);
    }
    if (handle != NULL) {
        g_real_glx_get_proc = (glx_get_proc_t)dlsym(handle, "glXGetProcAddress");
    }
    if (g_real_glx_get_proc == NULL) {
        __android_log_print(ANDROID_LOG_ERROR, BRIDGE_TAG, "Failed to resolve glXGetProcAddress: %s", dlerror());
    }
}

static void radv_xclipse_bootstrap_once(void) {
    if (!resolve_self_dir(g_self_dir, sizeof(g_self_dir))) {
        __android_log_print(ANDROID_LOG_ERROR, BRIDGE_TAG, "Failed to locate plugin nativeLibraryDir");
        return;
    }

    const char *base_cache = resolve_base_cache_dir();
    ensure_dir(base_cache);

    char shader_cache[PATH_MAX];
    const char *shader_cache_dir = base_cache;
    int cn = snprintf(shader_cache, sizeof(shader_cache), "%s/radv_xclipse540_cache", base_cache);
    if (cn > 0 && (size_t)cn < sizeof(shader_cache) && ensure_dir(shader_cache)) {
        shader_cache_dir = shader_cache;
    }

    const bool has_mesa_dir = resolve_mesa_dir(g_mesa_dir, sizeof(g_mesa_dir));
    const char *drivers_dir = has_mesa_dir ? g_mesa_dir : g_self_dir;

    setenv("LIBGL_DRIVERS_PATH", drivers_dir, 1);
    setenv("MESA_LOADER_DRIVER_OVERRIDE", "zink", 0);
    setenv("GALLIUM_DRIVER", "zink", 0);
    setenv("MESA_ANDROID_NO_KMS_SWRAST", "1", 0);
    setenv("MESA_SHADER_CACHE_DIR", shader_cache_dir, 1);
    setenv("MESA_GLSL_CACHE_DIR", shader_cache_dir, 1);
    setenv("MESA_SHADER_CACHE_MAX_SIZE", "512M", 0);
    setenv("RADV_PERFTEST", "gpl", 0);

    if (file_exists_in_dir(drivers_dir, "libEGL_mesa.so")) {
        char egl_path[PATH_MAX];
        int en = snprintf(egl_path, sizeof(egl_path), "%s/libEGL_mesa.so", drivers_dir);
        if (en > 0 && (size_t)en < sizeof(egl_path)) {
            setenv("POJAVEXEC_EGL", egl_path, 1);
            setenv("LIBEGL_NAME", egl_path, 1);
            if (getenv("SFPEW_LAYER") == NULL) {
                setenv("SDL_EGL_LIBRARY", egl_path, 0);
            }
        }
    }

    const char *force_system = getenv("RADV_XCLIPSE_FORCE_SYSTEM");
    if (force_system != NULL && strcmp(force_system, "1") == 0) {
        __android_log_print(ANDROID_LOG_INFO, BRIDGE_TAG, "System Vulkan driver forced via RADV_XCLIPSE_FORCE_SYSTEM=1");
        return;
    }

    write_runtime_icd_json(g_self_dir, base_cache);

    const char *existing_vk = getenv("VULKAN_PTR");
    if (existing_vk != NULL && existing_vk[0] != '\0') {
        __android_log_print(ANDROID_LOG_INFO, BRIDGE_TAG, "Preserving existing VULKAN_PTR=0x%s", existing_vk);
        return;
    }

    void *vk_handle = radv_ns_open_vulkan(g_self_dir, RADV_DRIVER_SO, base_cache);
    if (vk_handle != NULL) {
        char ptr_buf[32];
        snprintf(ptr_buf, sizeof(ptr_buf), "%zx", (uintptr_t)vk_handle);
        setenv("VULKAN_PTR", ptr_buf, 1);
        __android_log_print(
            ANDROID_LOG_INFO,
            BRIDGE_TAG,
            "Activated RADV Xclipse 540 (%s/%s), mesa=%s, cache=%s, VULKAN_PTR=0x%s",
            g_self_dir,
            RADV_DRIVER_SO,
            drivers_dir,
            shader_cache_dir,
            ptr_buf
        );
    } else {
        __android_log_print(
            ANDROID_LOG_WARN,
            BRIDGE_TAG,
            "Custom RADV loader unavailable; falling back to system Vulkan"
        );
    }
}

__attribute__((constructor))
static void radv_xclipse_bootstrap(void) {
    pthread_once(&g_boot_once, radv_xclipse_bootstrap_once);
}

__attribute__((visibility("default"), used))
void *glXGetProcAddress(const char *proc_name) {
    pthread_once(&g_glx_once, init_real_glxshim);
    if (g_real_glx_get_proc == NULL) return NULL;
    return g_real_glx_get_proc(proc_name);
}

__attribute__((visibility("default"), used))
void *glXGetProcAddressARB(const char *proc_name) {
    return glXGetProcAddress(proc_name);
}
