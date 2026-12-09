#define _GNU_SOURCE
#include "radv_env.h"

#include <android/log.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define ENV_TAG "RADV-Xclipse540"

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

bool radv_resolve_self_dir(char *out, size_t out_len) {
    Dl_info info;
    if (dladdr((void *)&radv_resolve_self_dir, &info) == 0) return false;
    return extract_dir_from_path(info.dli_fname, out, out_len);
}

bool radv_file_exists_in_dir(const char *dir, const char *name) {
    if (dir == NULL || dir[0] == '\0') return false;
    char path[PATH_MAX];
    int n = snprintf(path, sizeof(path), "%s/%s", dir, name);
    return n > 0 && (size_t)n < sizeof(path) && access(path, R_OK) == 0;
}

static bool has_mesa_libs(const char *dir) {
    return radv_file_exists_in_dir(dir, "libzink_dri.so") ||
           radv_file_exists_in_dir(dir, "libEGL_mesa.so");
}

bool radv_resolve_mesa_dir(const char *self_dir, char *out, size_t out_len) {
    if (radv_file_exists_in_dir(self_dir, "libzink_dri.so")) {
        int n = snprintf(out, out_len, "%s", self_dir);
        return n > 0 && (size_t)n < out_len;
    }
    const char *host_dir = getenv("POJAV_NATIVEDIR");
    if (has_mesa_libs(host_dir)) {
        int n = snprintf(out, out_len, "%s", host_dir);
        return n > 0 && (size_t)n < out_len;
    }
    const char *ld_path = getenv("LD_LIBRARY_PATH");
    if (ld_path != NULL) {
        const char *p = ld_path;
        while (*p != '\0') {
            const char *sep = strchr(p, ':');
            size_t len = (sep != NULL) ? (size_t)(sep - p) : strlen(p);
            if (len > 0 && len < out_len) {
                memcpy(out, p, len);
                out[len] = '\0';
                if (has_mesa_libs(out)) return true;
            }
            if (sep == NULL) break;
            p = sep + 1;
        }
        out[0] = '\0';
    }
    void *egl = dlopen("libEGL_mesa.so", RTLD_LOCAL | RTLD_LAZY | RTLD_NOLOAD);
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

bool radv_ensure_dir(const char *path) {
    if (path == NULL || path[0] == '\0') return false;
    if (mkdir(path, 0755) == 0) return true;
    if (errno != EEXIST) return false;
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode) && access(path, W_OK | X_OK) == 0;
}

const char *radv_resolve_base_cache_dir(char *fallback_buf, size_t buf_len) {
    static const char *const kEnvKeys[] = {
        "TMPDIR", "XDG_CACHE_HOME", "MESA_SHADER_CACHE_DIR", "MESA_GLSL_CACHE_DIR"
    };
    for (size_t i = 0; i < sizeof(kEnvKeys) / sizeof(kEnvKeys[0]); ++i) {
        const char *dir = getenv(kEnvKeys[i]);
        if (dir != NULL && strncmp(dir, "/data/", 6) == 0 && radv_ensure_dir(dir)) return dir;
    }
    int fd = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        char pkg[256] = {0};
        ssize_t r = 0;
        do {
            r = read(fd, pkg, sizeof(pkg) - 1);
        } while (r < 0 && errno == EINTR);
        close(fd);
        if (r > 0) {
            char *colon = strchr(pkg, ':');
            if (colon != NULL) *colon = '\0';
            if (pkg[0] != '\0' && strchr(pkg, '/') == NULL) {
                unsigned user_id = (unsigned)(getuid() / 100000u);
                int n = snprintf(fallback_buf, buf_len, "/data/user/%u/%s/cache", user_id, pkg);
                if (n > 0 && (size_t)n < buf_len && radv_ensure_dir(fallback_buf)) {
                    return fallback_buf;
                }
                n = snprintf(fallback_buf, buf_len, "/data/data/%s/cache", pkg);
                if (n > 0 && (size_t)n < buf_len && radv_ensure_dir(fallback_buf)) {
                    return fallback_buf;
                }
            }
        }
    }
    for (size_t i = 0; i < sizeof(kEnvKeys) / sizeof(kEnvKeys[0]); ++i) {
        const char *dir = getenv(kEnvKeys[i]);
        if (dir != NULL && dir[0] != '\0' && radv_ensure_dir(dir)) return dir;
    }
    return "/data/local/tmp";
}

void radv_write_runtime_icd_json(
    const char *dir,
    const char *driver_so,
    const char *api_version,
    const char *cache_dir
) {
    if (dir == NULL || !radv_ensure_dir(cache_dir)) return;
    char icd_path[PATH_MAX];
    char tmp_path[PATH_MAX];
    int n1 = snprintf(icd_path, sizeof(icd_path), "%s/radv_icd.aarch64.json", cache_dir);
    int n2 = snprintf(tmp_path, sizeof(tmp_path), "%s/radv_icd.aarch64.json.%d.tmp", cache_dir, (int)getpid());
    if (n1 < 0 || (size_t)n1 >= sizeof(icd_path) || n2 < 0 || (size_t)n2 >= sizeof(tmp_path)) return;

    FILE *fp = fopen(tmp_path, "wbe");
    if (fp == NULL) {
        __android_log_print(ANDROID_LOG_WARN, ENV_TAG, "Cannot write ICD manifest to %s", tmp_path);
        return;
    }
    int written = fprintf(
        fp,
        "{\n  \"file_format_version\": \"1.0.0\",\n"
        "  \"ICD\": {\n    \"library_path\": \"%s/%s\",\n    \"api_version\": \"%s\"\n  }\n}\n",
        dir, driver_so, api_version
    );
    bool ok = (written > 0 && fflush(fp) == 0 && !ferror(fp));
    if (fclose(fp) != 0) ok = false;
    if (!ok || rename(tmp_path, icd_path) != 0) {
        unlink(tmp_path);
        return;
    }

    setenv("VK_ICD_FILENAMES", icd_path, 1);
    setenv("VK_DRIVER_FILES", icd_path, 1);
}
