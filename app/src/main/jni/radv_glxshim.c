#define _GNU_SOURCE
#include "radv_env.h"
#include "radv_nsbypass.h"

#include <android/log.h>
#include <dlfcn.h>
#include <limits.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define BRIDGE_TAG "RADV-Xclipse540"
#define RADV_DRIVER_SO "libvulkan_radeon.so"
#define RADV_API_VERSION "1.4.368"
#define RADV_BUILD_ID "1fb017b_x540_v2"

typedef void *(*glx_get_proc_t)(const char *proc_name);

static pthread_once_t g_boot_once = PTHREAD_ONCE_INIT;
static pthread_once_t g_glx_once = PTHREAD_ONCE_INIT;
static glx_get_proc_t g_real_glx_get_proc = NULL;
static char g_self_dir[PATH_MAX] = {0};
static char g_mesa_dir[PATH_MAX] = {0};

static void *try_load_lib(const char *lib_name) {
    const char *dirs[2] = { g_mesa_dir, g_self_dir };
    for (size_t i = 0; i < 2; ++i) {
        if (dirs[i][0] == '\0') continue;
        char path[PATH_MAX];
        int n = snprintf(path, sizeof(path), "%s/%s", dirs[i], lib_name);
        if (n > 0 && (size_t)n < sizeof(path) && access(path, R_OK) == 0) {
            void *h = dlopen(path, RTLD_LOCAL | RTLD_NOW);
            if (h != NULL) return h;
        }
    }
    return dlopen(lib_name, RTLD_LOCAL | RTLD_NOW);
}

static void init_real_glxshim(void) {
    if (g_self_dir[0] == '\0') radv_resolve_self_dir(g_self_dir, sizeof(g_self_dir));
    if (g_mesa_dir[0] == '\0') radv_resolve_mesa_dir(g_self_dir, g_mesa_dir, sizeof(g_mesa_dir));

    void *handle = try_load_lib("libglxshim.so");
    if (handle != NULL) {
        g_real_glx_get_proc = (glx_get_proc_t)dlsym(handle, "glXGetProcAddress");
        if (g_real_glx_get_proc == NULL) dlclose(handle);
    }
    if (g_real_glx_get_proc == NULL) {
        void *egl = try_load_lib("libEGL_mesa.so");
        if (egl != NULL) {
            g_real_glx_get_proc = (glx_get_proc_t)dlsym(egl, "eglGetProcAddress");
            if (g_real_glx_get_proc == NULL) dlclose(egl);
        }
    }
    if (g_real_glx_get_proc == NULL) {
        __android_log_print(ANDROID_LOG_ERROR, BRIDGE_TAG, "Failed to resolve GLX/EGL proc loader: %s", dlerror());
    }
}

static void radv_xclipse_bootstrap_once(void) {
    if (!radv_resolve_self_dir(g_self_dir, sizeof(g_self_dir))) {
        __android_log_print(ANDROID_LOG_ERROR, BRIDGE_TAG, "Failed to locate plugin nativeLibraryDir");
        return;
    }

    const bool has_mesa_dir = radv_resolve_mesa_dir(g_self_dir, g_mesa_dir, sizeof(g_mesa_dir));
    const char *drivers_dir = has_mesa_dir ? g_mesa_dir : g_self_dir;

    setenv("LIBGL_DRIVERS_PATH", drivers_dir, 1);
    setenv("MESA_LOADER_DRIVER_OVERRIDE", "zink", 0);
    setenv("GALLIUM_DRIVER", "zink", 0);
    setenv("MESA_ANDROID_NO_KMS_SWRAST", "1", 0);

    if (radv_file_exists_in_dir(drivers_dir, "libEGL_mesa.so")) {
        char egl_path[PATH_MAX];
        int en = snprintf(egl_path, sizeof(egl_path), "%s/libEGL_mesa.so", drivers_dir);
        if (en > 0 && (size_t)en < sizeof(egl_path)) {
            setenv("POJAVEXEC_EGL", egl_path, 1);
            setenv("LIBEGL_NAME", egl_path, 1);
            if (getenv("SFPEW_LAYER") == NULL) {
                setenv("SDL_EGL_LIBRARY", egl_path, 0);
            } else {
                __android_log_print(
                    ANDROID_LOG_WARN,
                    BRIDGE_TAG,
                    "SFPEW_LAYER is active; disable SFPEW in Zalith Launcher 2 for optimal OpenGL 4.6 performance"
                );
            }
        }
    }

    const char *force_system = getenv("RADV_XCLIPSE_FORCE_SYSTEM");
    if (force_system != NULL && strcmp(force_system, "1") == 0) {
        __android_log_print(ANDROID_LOG_INFO, BRIDGE_TAG, "System Vulkan driver forced via RADV_XCLIPSE_FORCE_SYSTEM=1");
        return;
    }

    char pkg_cache_buf[PATH_MAX] = {0};
    const char *base_cache = radv_resolve_base_cache_dir(pkg_cache_buf, sizeof(pkg_cache_buf));
    radv_ensure_dir(base_cache);

    char shader_cache[PATH_MAX];
    const char *shader_cache_dir = base_cache;
    int cn = snprintf(
        shader_cache,
        sizeof(shader_cache),
        "%s/radv_xclipse540_cache_" RADV_BUILD_ID,
        base_cache
    );
    if (cn > 0 && (size_t)cn < sizeof(shader_cache) && radv_ensure_dir(shader_cache)) {
        shader_cache_dir = shader_cache;
    }

    setenv("MESA_SHADER_CACHE_DIR", shader_cache_dir, 1);
    setenv("MESA_GLSL_CACHE_DIR", shader_cache_dir, 1);
    setenv("MESA_SHADER_CACHE_MAX_SIZE", "512M", 0);
    setenv("MESA_SHADER_CACHE_DISABLE", "false", 0);
    setenv("MESA_GLSL_CACHE_DISABLE", "false", 0);
    setenv("RADV_XCLIPSE_RBCLEAN", "0", 0);
    setenv("RADV_XCLIPSE_PBB", "0", 0);
    setenv("RADV_XCLIPSE_ALTRBS", "1", 0);
    setenv("RADV_XCLIPSE_PERFMOD", "4", 0);
    setenv("RADV_XCLIPSE_DELAY_ALU", "0", 0);
    setenv("RADV_XCLIPSE_TEX4K", "0", 0);
    setenv("RADV_XCLIPSE_FILTER3D", "0", 0);

    radv_write_runtime_icd_json(g_self_dir, RADV_DRIVER_SO, RADV_API_VERSION, base_cache);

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
            "Activated RADV Xclipse 540 [" RADV_BUILD_ID "] (%s/%s), mesa=%s, cache=%s, VULKAN_PTR=0x%s",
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
    if (proc_name == NULL) return NULL;
    pthread_once(&g_glx_once, init_real_glxshim);
    return (g_real_glx_get_proc != NULL) ? g_real_glx_get_proc(proc_name) : NULL;
}

__attribute__((visibility("default"), used))
void *glXGetProcAddressARB(const char *proc_name) {
    return glXGetProcAddress(proc_name);
}
