# RADV Xclipse 540 Renderer Plugin for Zalith Launcher 2

> [!NOTE]
> This project was created with AI (Gemini) and may contain mistakes or inaccuracies. It was built solely to help me play Minecraft more smoothly on Zalith Launcher 2 (ZL2).

A dedicated, high-performance **Mesa RADV + Kopper Zink** renderer plugin for **Zalith Launcher 2**, engineered specifically for **Samsung Galaxy A56** (Exynos 1580 / Xclipse 540 GPU, RDNA 3 architecture, Android 15+, `arm64-v8a`).

## Overview

Samsung's stock Android Vulkan driver on Exynos/Xclipse devices has shader compiler quirks and limited compatibility with desktop OpenGL translation layers like Zink. This plugin bundles **Mesa RADV (`radv-xclipse` v1.9.0 / Mesa 27.0.0-devel)** alongside a lightweight, pure-C Android 15+ native linker bridge (`libradv_glxshim.so` + `libradv_linkerhook.so`) that injects `libvulkan_radeon.so` cleanly into Zalith Launcher 2 without root access, while dynamically reusing Zalith Launcher 2's built-in Kopper Zink stack (`$POJAV_NATIVEDIR`) so every packaged library in this plugin is strictly **16 KB page-size aligned**.

### Verified Real-Device Results

Tested on physical **Samsung Galaxy A56 (`SM-A566B`, SoC `s5e8855`, `arm64-v8a`, Android 17 / API 37)** running **Zalith Launcher 2 (v2.9.2)**:

| Mode & Workload | Detected Device / Driver | Verified Result |
|---|---|---|
| **OpenGL (Kopper Zink -> RADV)**<br>Minecraft 1.21.11 Fabric (`Sodium`) | `zink (AMD Radeon Graphics (RADV ARIEL))`<br>`OpenGL 4.6 (Compatibility Profile) Mesa 23.0.4 (git-9ea0decb31)` | DSA enabled, `0` GL/shader errors; 5-min benchmark vs MobileGlues 2.0.1 (`SFPEW`): `0.68%` vs `6.55%` legacy jank, `10 ms` vs `4950 ms` GPU P99 frametime, lower CPU load (`346%` vs `407%`) |
| **Native Vulkan**<br>Minecraft 26.3 Fabric (`Sodium + Iris + ImmediatelyFast`) | `AMD Radeon Graphics (RADV ARIEL)`<br>`Vulkan 1.4.368 radv Mesa 27.0.0-devel (git-cc87fdf712)` | `VK_EXT_graphics_pipeline_library`, Iris geometry & tessellation shaders active; passed `10m56s` Overworld + Nether Fortress soak test with `0` crashes/errors/leaks (`38.2°C` peak) |

## Technical Architecture

### How RADV Injection Works Without Root
1. Zalith Launcher 2 loads the plugin via `fclPlugin_V2` metadata and calls `dlopen()` on `libradv_glxshim.so` (`rendererGLPath`) before launching the JVM.
2. `libradv_glxshim.so`'s constructor resolves its own `nativeLibraryDir`, locates Zalith Launcher 2's bundled Kopper Zink directory (`$POJAV_NATIVEDIR`, pointing `LIBGL_DRIVERS_PATH` and `POJAVEXEC_EGL` / `SDL_EGL_LIBRARY` to it), creates an isolated shader cache directory (`<TMPDIR>/radv_xclipse540_cache`), and writes a live `<TMPDIR>/radv_icd.aarch64.json` pointing to `libvulkan_radeon.so`.
3. `radv_nsbypass.c` resolves internal Android linker namespace APIs on AArch64 (handling both `BL`/`B` trampolines and page boundaries) and creates an isolated `radv_xclipse_ns` namespace with access to `/system/lib64` (`libhardware.so`, `libsync.so`).
4. `libradv_linkerhook.so` (`-Wl,-z,global`) is loaded into `radv_xclipse_ns` alongside `libvulkan_radeon.so`. A unique SONAME-patched copy of `/system/lib64/libvulkan.so` is loaded via `memfd_create` (with automatic `TMPDIR` fallback), redirecting Samsung's `vulkan.samsung.so` HAL lookup directly to `libvulkan_radeon.so`.
5. The hooked `libvulkan.so` handle is exported to `VULKAN_PTR`, which is consumed automatically by both **Kopper Zink (`libzink_dri.so`)** and **LWJGL / SDL3 native Vulkan**.
6. `rendererId` is set to `opengles3_desktopgl` so Zalith Launcher 2 binds desktop `EGL_OPENGL_API` via zero-copy `gl_bridge` without overwriting `VULKAN_PTR`.

### Packaged Native Libraries (`lib/arm64-v8a/`)

All libraries are packaged with `useLegacyPackaging = true` (which injects `android:extractNativeLibs="true"`) for direct extraction into `nativeLibraryDir`, audited with `llvm-readelf -l/-d` (**100% 16 KB `0x4000` aligned**, zero unresolved `NEEDED` entries, `pageSizeCompat=0` on Android 17):

| Library | Size | Alignment | Role |
|---|---:|---|---|
| `libvulkan_radeon.so` | 18.02 MB | 16 KB (`0x4000`) | Mesa RADV 27.0.0-devel Vulkan 1.4.368 ICD/HAL (`ARIEL` / Xclipse 540) |
| `libradv_glxshim.so` | 17.8 KB | 16 KB (`0x4000`) | Native bootstrap (`VULKAN_PTR`, cache/ICD init, host Kopper Zink discovery) & GLX proxy |
| `libradv_linkerhook.so` | 5.8 KB | 16 KB (`0x4000`) | Global namespace hook redirecting `vulkan.*.so` -> `libvulkan_radeon.so` |

*(OpenGL-over-Vulkan libraries `libEGL_mesa.so`, `libzink_dri.so`, `libglxshim.so`, `libglapi.so`, and `libcutils.so` are reused directly from Zalith Launcher 2's `$POJAV_NATIVEDIR` rather than duplicated inside the plugin APK.)*

## Environment Configuration

### Fixed Performance & Compatibility Variables

| Variable | Value | Purpose |
|---|---|---|
| `LIBGL_ES` | `3` | Configures the launcher's OpenGL ES bridge level (`opengles3_desktopgl`) |
| `MESA_LOADER_DRIVER_OVERRIDE` | `zink` | Forces Mesa EGL to load `libzink_dri.so` |
| `GALLIUM_DRIVER` | `zink` | Forces Gallium backend to Zink |
| `MESA_ANDROID_NO_KMS_SWRAST` | `1` | Prevents software rasterizer fallback |
| `RADV_PERFTEST` | `gpl` | Enables Graphics Pipeline Library to eliminate shader compile stutter |
| `MESA_SHADER_CACHE_MAX_SIZE` | `512M` | Large persistent shader cache in `<TMPDIR>/radv_xclipse540_cache` |
| `MESA_SHADER_CACHE_DISABLE` | `false` | Explicitly keeps Mesa shader disk cache enabled |
| `MESA_GL_VERSION_OVERRIDE` | `4.6` | Exposes OpenGL 4.6 (Core & Compatibility Profiles) for Sodium / Iris Shaders |
| `MESA_GLSL_VERSION_OVERRIDE` | `460` | Exposes GLSL 4.60 |
| `force_glsl_extensions_warn` | `true` | Downgrades missing `#extension` directives in mod shaders from error to warning |
| `allow_higher_compat_version` | `true` | Improves compatibility with legacy OpenGL contexts |
| `allow_glsl_extension_directive_midshader` | `true` | Allows mid-shader `#extension` blocks used by Iris / OptiFine shader packs |
| `MESA_SHADER_CACHE_DIR` / `MESA_GLSL_CACHE_DIR` | `<TMPDIR>/radv_xclipse540_cache` | Exported at runtime by `libradv_glxshim.so` to isolate RADV + Zink caches from Samsung's stock driver |
| `VK_ICD_FILENAMES` / `VK_DRIVER_FILES` | `<TMPDIR>/radv_icd.aarch64.json` | Exported at runtime by `libradv_glxshim.so` to point Khronos Vulkan loaders to `libvulkan_radeon.so` |

### Configurable Toggles in Zalith Launcher 2 UI

- **Disable DCC compression (`RADV_XCLIPSE_DCC=0`)** — Off by default (DCC stays active for maximum RDNA 3 memory bandwidth). Enable if you encounter black, corrupted, or flickering textures.
- **Enable RADV Xclipse diagnostic logcat (`RADV_XCLIPSE_LOG=1`)** — Off by default. Enable to print `[BUILD] Mesa 27.0.0-devel` and `[ARM]` runtime diagnostics to `logcat`.

## Installation & Setup

1. Download the signed release APK (`RADV-Xclipse540-v1.9.0-release.apk`) from **Releases** and install it on your Galaxy A56.
2. *(Optional)* Open the installed plugin app once to confirm `Native libs extracted: 3` in `nativeLibraryDir`.
3. Open **Zalith Launcher 2** -> **Settings** -> **Renderer**.
4. Select **`RADV Xclipse 540`**.
5. **Important:** Keep **SFPEW** disabled (SFPEW is meant for GLES wrappers like MobileGlues and hurts performance on Mesa OpenGL 4.6) and keep **Use System Vulkan Driver** turned **OFF** so Zalith Launcher 2 uses the `VULKAN_PTR` handle exported by this plugin.
6. Launch Minecraft. Both OpenGL/Zink (e.g., 1.17–1.21.11) and Minecraft 26.3+ Native Vulkan automatically route through RADV Xclipse 540.

## Troubleshooting

- **Black or flickering textures:** Enable the `Disable DCC compression` toggle inside Zalith Launcher 2's renderer settings for this plugin (`RADV_XCLIPSE_DCC=0`).
- **Verify RADV is active:** Enable `Enable RADV Xclipse diagnostic logcat` (`RADV_XCLIPSE_LOG=1`) and run:
  ```bash
  adb logcat -d | grep -iE "RADV-|RADV_BUILD|RADV_ARM|zink"
  ```
  Look for `Redirecting sphal vulkan.samsung.so -> libvulkan_radeon.so` and `[BUILD] Mesa 27.0.0-devel`.
- **Force fallback to stock Samsung driver (debugging only):** Set `RADV_XCLIPSE_FORCE_SYSTEM=1` in custom environment variables.
- **Upgrading between Debug and Release APKs:** Uninstall the previous variant before installing a differently signed APK.

## Building from Source

### Prerequisites
- **JDK:** 21
- **Android SDK:** Platform 35, Build-Tools `35.0.0`
- **Android NDK:** `29.0.14206865`
- **CMake:** `3.31.6`

### Commands

```bash
# Debug build
./gradlew assembleDebug

# Signed Release build (R8 Full Mode + APK Signature Scheme v3)
./gradlew assembleRelease
```

To sign Release builds with your own keystore, either export environment variables:
```bash
export RADV_KEYSTORE_PATH="/path/to/release.jks"
export RADV_KEYSTORE_PASSWORD="..."
export RADV_KEY_ALIAS="..."
export RADV_KEY_PASSWORD="..."
```
or create a gitignored `keystore.properties` file in the repository root:
```properties
# storeFile is resolved relative to app/
storeFile=keystore/release.jks
storePassword=...
keyAlias=...
keyPassword=...
```
If no release keystore is configured, `assembleRelease` safely falls back to the debug signing config.

## Compatibility

- **Primary target:** Samsung Galaxy A56 (`SM-A566B`, Exynos 1580, Xclipse 540 `ARIEL`, Android 15–17, `arm64-v8a`)
- **Minimum requirements:** Android 14+ (`minSdk 34`, matching `libvulkan_radeon.so`'s NDK API 34 ABI), `arm64-v8a`, compatible with both `4 KB` and `16 KB` page-size kernels (`pageSizeCompat=0`)
- **All Xclipse GPUs supported upstream by `radv-xclipse` v1.9.0:** Xclipse 920 (S22), 530 (A55), 940 (S24), 540 (A56 / Tab S10 FE), 550 (A57), 950 (Z Flip7 / S26 FE), 960 (S26). *(Note: Ray tracing is broken on 950/960; hardware RT is absent on 530/540/550.)*

## Credits & Licenses

- **Plugin template & Gradle DSL:** [ZalithLauncher/RendererPlugin-v2](https://github.com/ZalithLauncher/RendererPlugin-v2)
- **Mesa RADV Xclipse driver (`libvulkan_radeon.so`):** [JimVulkan/radv-xclipse](https://github.com/JimVulkan/radv-xclipse) (MIT / Mesa; full third-party notices bundled in `app/src/main/assets/RADV_NOTICE.txt`)
- **Kopper Zink runtime (reused from host launcher):** [ZalithLauncher/ZalithLauncher2](https://github.com/ZalithLauncher/ZalithLauncher2)
- **Android linker namespace bypass & HAL hook design:** Inspired by [bylaws/libadrenotools](https://github.com/bylaws/libadrenotools) & [bylaws/liblinkernsbypass](https://github.com/bylaws/liblinkernsbypass)

Plugin wrapper code and configuration are released under the [MIT License](LICENSE). This project is not affiliated with Samsung, AMD, Mesa, or Mojang.
