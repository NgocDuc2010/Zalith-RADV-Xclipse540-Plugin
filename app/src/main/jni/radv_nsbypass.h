#ifndef RADV_NSBYPASS_H
#define RADV_NSBYPASS_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Loads a private copy of Android's /system/lib64/libvulkan.so inside an isolated
 * linker namespace whose HAL loader is redirected to <plugin_dir>/<driver_name>.
 *
 * Returns a valid dlopen handle to the hooked libvulkan.so, or NULL on failure.
 */
void *radv_ns_open_vulkan(
    const char *plugin_dir,
    const char *driver_name,
    const char *cache_dir
);

#ifdef __cplusplus
}
#endif

#endif
