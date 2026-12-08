#define _GNU_SOURCE
#include "radv_elf_patch.h"

#include <android/api-level.h>
#include <android/log.h>
#include <dlfcn.h>
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#define PATCH_TAG "RADV-ElfPatch"
#define SYSTEM_VULKAN_SO "/system/lib64/libvulkan.so"

#ifndef __NR_memfd_create
#define __NR_memfd_create 279
#endif

#ifndef MFD_CLOEXEC
#define MFD_CLOEXEC 0x0001U
#endif

static bool patch_elf_soname(const char *src_path, int dst_fd, uint16_t patch_id) {
    int src_fd = open(src_path, O_RDONLY | O_CLOEXEC);
    if (src_fd < 0) return false;

    struct stat st;
    if (fstat(src_fd, &st) != 0 || st.st_size <= (off_t)sizeof(Elf64_Ehdr)) {
        close(src_fd);
        return false;
    }

    if (ftruncate(dst_fd, st.st_size) != 0) {
        close(src_fd);
        return false;
    }

    uint8_t *buf = mmap(NULL, (size_t)st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, dst_fd, 0);
    if (buf == MAP_FAILED) {
        close(src_fd);
        return false;
    }

    size_t total = 0;
    while (total < (size_t)st.st_size) {
        ssize_t n = read(src_fd, buf + total, (size_t)st.st_size - total);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            munmap(buf, (size_t)st.st_size);
            close(src_fd);
            return false;
        }
        total += (size_t)n;
    }
    close(src_fd);

    bool patched = false;
    size_t file_size = (size_t)st.st_size;
    Elf64_Ehdr *ehdr = (Elf64_Ehdr *)buf;
    bool valid_elf = (memcmp(ehdr->e_ident, ELFMAG, SELFMAG) == 0) &&
                     (ehdr->e_ident[EI_CLASS] == ELFCLASS64) &&
                     (ehdr->e_shentsize == sizeof(Elf64_Shdr)) &&
                     (ehdr->e_shoff > 0) &&
                     (ehdr->e_shnum > 0) &&
                     (ehdr->e_shoff <= file_size) &&
                     ((size_t)ehdr->e_shnum <= (file_size - (size_t)ehdr->e_shoff) / sizeof(Elf64_Shdr));

    if (valid_elf) {
        Elf64_Shdr *shdrs = (Elf64_Shdr *)(buf + ehdr->e_shoff);
        for (Elf64_Half i = 0; i < ehdr->e_shnum; ++i) {
            if (shdrs[i].sh_type != SHT_DYNAMIC || shdrs[i].sh_entsize != sizeof(Elf64_Dyn)) continue;
            if (shdrs[i].sh_link >= ehdr->e_shnum) continue;
            if (shdrs[i].sh_offset > file_size || shdrs[i].sh_size > file_size - shdrs[i].sh_offset) continue;

            Elf64_Shdr *str_sec = &shdrs[shdrs[i].sh_link];
            if (str_sec->sh_offset > file_size || str_sec->sh_size > file_size - str_sec->sh_offset) continue;

            char *strtab = (char *)(buf + str_sec->sh_offset);
            size_t strtab_size = (size_t)str_sec->sh_size;
            Elf64_Dyn *dyns = (Elf64_Dyn *)(buf + shdrs[i].sh_offset);
            size_t count = (size_t)(shdrs[i].sh_size / sizeof(Elf64_Dyn));
            for (size_t k = 0; k < count; ++k) {
                if (dyns[k].d_tag == DT_SONAME && dyns[k].d_un.d_val < strtab_size) {
                    char *soname = strtab + dyns[k].d_un.d_val;
                    size_t max_len = strtab_size - (size_t)dyns[k].d_un.d_val;
                    char tag[4];
                    snprintf(tag, sizeof(tag), "%03x", (unsigned)(patch_id & 0x0FFFu));
                    for (size_t c = 0; c < 3 && c + 1 < max_len && soname[c] != '\0'; ++c) {
                        soname[c] = tag[c];
                    }
                    patched = true;
                    break;
                }
            }
            if (patched) break;
        }
    }

    munmap(buf, file_size);
    return patched;
}

static void *dlopen_fd_in_ns(int fd, struct android_namespace_t *ns) {
    char fd_path[64];
    snprintf(fd_path, sizeof(fd_path), "/proc/self/fd/%d", fd);

    android_dlextinfo ext;
    memset(&ext, 0, sizeof(ext));
    ext.flags = ANDROID_DLEXT_USE_NAMESPACE | ANDROID_DLEXT_USE_LIBRARY_FD;
    ext.library_fd = fd;
    ext.library_namespace = ns;
    return android_dlopen_ext(fd_path, RTLD_LOCAL | RTLD_NOW, &ext);
}

void *radv_dlopen_unique_libvulkan(
    struct android_namespace_t *ns,
    const char *cache_dir
) {
    static _Atomic(uint16_t) s_patch_id = 0x540u;
    uint16_t id = atomic_fetch_add_explicit(&s_patch_id, 1u, memory_order_relaxed);

    if (android_get_device_api_level() >= 29) {
        int mfd = (int)syscall(__NR_memfd_create, "libvulkan_radv.so", MFD_CLOEXEC);
        if (mfd >= 0) {
            void *h = NULL;
            if (patch_elf_soname(SYSTEM_VULKAN_SO, mfd, id)) {
                h = dlopen_fd_in_ns(mfd, ns);
                if (h == NULL) {
                    __android_log_print(ANDROID_LOG_WARN, PATCH_TAG, "memfd dlopen failed: %s", dlerror());
                }
            }
            close(mfd);
            if (h != NULL) return h;
        }
    }

    if (cache_dir == NULL || cache_dir[0] == '\0') return NULL;
    char tmp_path[PATH_MAX];
    int n = snprintf(tmp_path, sizeof(tmp_path), "%s/radv_vk_%d_%u.so", cache_dir, (int)getpid(), (unsigned)id);
    if (n < 0 || (size_t)n >= sizeof(tmp_path)) return NULL;
    int fd = open(tmp_path, O_CREAT | O_RDWR | O_TRUNC | O_CLOEXEC, S_IRUSR | S_IWUSR);
    if (fd < 0) return NULL;

    void *handle = NULL;
    if (patch_elf_soname(SYSTEM_VULKAN_SO, fd, id)) {
        handle = dlopen_fd_in_ns(fd, ns);
    }
    unlink(tmp_path);
    close(fd);
    return handle;
}
