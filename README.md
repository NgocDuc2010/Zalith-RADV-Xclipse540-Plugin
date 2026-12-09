# RADV Xclipse 540 Renderer Plugin for Zalith Launcher 2

> [!NOTE]
> This project was created with AI (Gemini) and may contain mistakes or inaccuracies. It was built solely to help me play Minecraft more smoothly on Zalith Launcher 2 (ZL2).

A dedicated, high-performance **Mesa RADV + Kopper Zink** renderer plugin for **Zalith Launcher 2**, engineered specifically for **Samsung Galaxy A56** (Exynos 1580 / Xclipse 540 GPU, RDNA 3 architecture, Android 14+, `arm64-v8a`).

## Overview

Samsung's stock Android Vulkan driver on Exynos/Xclipse devices has shader compiler quirks and limited compatibility with desktop OpenGL translation layers like Zink. This plugin bundles a **custom Xclipse 540 build of Mesa RADV (`radv-xclipse` `1fb017b-x540`, Mesa `27.0.0-devel-lto-x540`, compiled with `-O2 -march=armv8.2-a` + ThinLTO, no Xclipse 920 PGO profile)** paired with a Minecraft-tuned Xclipse 540 runtime profile and a pure-C, rootless Android 14–17 native linker bridge (`libradv_glxshim.so` + `libradv_linkerhook.so`). It injects `libvulkan_radeon.so` cleanly into Zalith Launcher 2 while dynamically reusing Zalith Launcher 2's built-in Kopper Zink stack (`$POJAV_NATIVEDIR`), ensuring every packaged library is strictly **16 KB page-size aligned** (`pageSizeCompat=0`).

**Release Channels:** Both **`v1.9.0` (`cc87fdf`)** and **`v1.9.5` (`1fb017b-x540`)** are currently marked as **Pre-releases** while under ongoing Galaxy A56 real-device validation. **`v1.9.5` (`1fb017b-x540`)** supersedes the initial unpatched `1fb017b` release with a dedicated Xclipse 540 driver compilation and plugin overhaul that fixes texture corruption, cutout-shader stalls, and cache collisions:
- **Custom `1fb017b-x540` Driver Fixes (compiled from `JimVulkan/radv-xclipse` `1fb017b`):**
  - Compiled without upstream's Xclipse 920 PGO profile (`pgo/radv.profdata`) and switched from `-O3` to `-O2` + ThinLTO for tighter L1 instruction-cache footprint on Cortex-A720/A520 (`558 KB` smaller `.so`);
  - Reverted all 6 unsafe `1fb017b` dynamic-state/VS/push-constant `memcmp` early-returns (`radv_cmd_set_depth_bias`, `blend_constants`, `viewport`, `scissor`, `emitted_ngg_vs`, `push_constant_clean_stages`);
  - Scoped `vcmpx_exec_war` strictly to memory-writing / barrier / LDS / Compute / Task / Mesh shaders so read-only Minecraft cutout `discard` fragment shaders skip unnecessary per-pixel waits;
  - Restored Xclipse 540 defaults (`ALTRBS=1`, `PERFMOD=4`, upstream `pbb.on=false`, kernel `conformant_trunc_coord`, `delay_alu=false`, `sampler2DViewOf3D=false`) while retaining `1fb017b`'s occlusion/pipeline-stats `device lost` fix, deferred BCn compute flushes, and `0x144d` vendor ID;
  - Separated RADV Mesa 27 BLAKE3 disk cache (`radv_xclipse_shader_cache`) from Zalith Launcher 2's Kopper Zink Mesa 23.0.4 SHA-1 cache (`mesa_shader_cache`), plus added an in-memory ELF `PT_NOTE` `build_id` fallback for isolated Android linker namespaces.

### Verified Real-Device Results

Tested on physical **Samsung Galaxy A56 (`SM-A566B`, SoC `s5e8855`, `arm64-v8a`, Android 17 / API 37)** running **Zalith Launcher 2 (v2.9.2)**:

| Mode & Workload | Detected Device / Driver | Verified Result |
|---|---|---|
| **OpenGL (Kopper Zink -> unpatched `1fb017b` baseline)**<br>Minecraft 26.1.2 Fabric (`Sodium 0.9.4 + ImmediatelyFast 1.15.3`) | `zink (AMD Radeon Graphics (RADV ARIEL))`<br>`OpenGL 4.6 (Compatibility Profile) Mesa 23.0.4 (git-9ea0decb31)` | Baseline recorded prior to the `1fb017b-x540` custom build: `0` API/shader/crash errors in `logcat`, 5-min warm-cache run **`2 ms` GPU P50 / `12 ms` GPU P99**, `5 ms` frame P50, `4.20%` legacy jank, `297.5%` avg CPU, `37.3°C` peak *(occasional texture/render glitches on raw `1fb017b` motivated the custom `1fb017b-x540` patches)* |
| **Native Vulkan (unpatched `1fb017b` baseline)**<br>Minecraft 26.4 Fabric (`Sodium 0.9.4 + Iris 1.12.3 + ImmediatelyFast 1.18.0`) | `AMD Radeon Graphics (RADV ARIEL) (0x144d)`<br>`Vulkan 1.4.368 radv Mesa 27.0.0-devel-lto (git-1fb017bd6f)` | Baseline recorded prior to the `1fb017b-x540` custom build: `VK_EXT_graphics_pipeline_library`, Iris geometry & tessellation shaders active; 5-min run (`14,820` frames) **`2 ms` GPU P50 / `10 ms` GPU P99**, **`3.15%` legacy jank**, `0.20%` missed vsync, `603.1 MB` Graphics memory (`~380 MB` less than Zink), `38.2°C` peak (`+0.1°C`), `0` API errors |
| **OpenGL vs MobileGlues Baseline (`cc87fdf`)**<br>Minecraft 1.21.11 Fabric (`Sodium`) | `zink (AMD Radeon Graphics (RADV ARIEL))`<br>`OpenGL 4.6 (Compatibility Profile) Mesa 23.0.4` | 5-min benchmark vs MobileGlues 2.0.1 (`SFPEW`): `0.68%` vs `6.55%` legacy jank, `10 ms` vs `4950 ms` GPU P99 frametime, lower CPU load (`346%` vs `407%`) |
| **Long Soak Test (`cc87fdf`)**<br>Minecraft 26.3 Fabric (`Sodium + Iris + ImmediatelyFast`) | `AMD Radeon Graphics (RADV ARIEL)`<br>`Vulkan 1.4.368 radv Mesa 27.0.0-devel` | Continuous `10m56s` Overworld + Nether Fortress soak test with `0` crashes, errors, or memory leaks (`38.2°C` peak) |

## Technical Architecture

### How RADV Injection Works Without Root
1. Zalith Launcher 2 loads the plugin via `fclPlugin_V2` metadata and calls `dlopen()` on `libradv_glxshim.so` (`rendererGLPath`) before launching the JVM.
2. `radv_env.c` resolves the plugin's `nativeLibraryDir`, locates Zalith Launcher 2's bundled Kopper Zink directory cleanly via `$POJAV_NATIVEDIR` / `LD_LIBRARY_PATH` (side-effect-free `access()` + `RTLD_NOLOAD` fallback, pointing `LIBGL_DRIVERS_PATH` plus `POJAVEXEC_EGL` / `LIBEGL_NAME` / `SDL_EGL_LIBRARY` to it), prefers internal `/data/` (`TMPDIR` / `/data/user/<id>/<pkg>/cache`) to isolate a per-build directory (`radv_xclipse540_cache_1fb017b_x540_v2`) where RADV (`radv_xclipse_shader_cache`) and Zink (`mesa_shader_cache`) never collide, and atomically writes `radv_icd.aarch64.json` via `rename()`.
3. `radv_nsbypass.c` resolves internal Android linker namespace APIs on AArch64 (symbol lookup first, with XOM-safe `mprotect()` check on `BL`/`B` trampolines) and creates an isolated `radv_xclipse_ns` namespace with `/system/lib64` and APEX Bionic access.
4. `libradv_linkerhook.so` (`-Wl,-z,global`) and `libvulkan_radeon.so` are loaded into `radv_xclipse_ns` with `RTLD_NODELETE`. `radv_elf_patch.c` loads a unique SONAME-patched copy of `/system/lib64/libvulkan.so` (`SHT_DYNAMIC` + `PT_DYNAMIC` fallback, via `memfd_create` or `TMPDIR`), redirecting Samsung's `vulkan.samsung.so` HAL lookup directly to `libvulkan_radeon.so`.
5. The hooked `libvulkan.so` handle (`RTLD_NODELETE`) is exported to `VULKAN_PTR`, which is consumed automatically by both **Kopper Zink (`libzink_dri.so`)** and **LWJGL / SDL3 native Vulkan**, while `glXGetProcAddress` proxies cleanly to `libglxshim.so` (with automatic `libEGL_mesa.so` `eglGetProcAddress` fallback).
6. `rendererId` is set to `opengles3_desktopgl` so Zalith Launcher 2 binds desktop `EGL_OPENGL_API` via zero-copy `gl_bridge` without overwriting `VULKAN_PTR`.

### Packaged Native Libraries (`lib/arm64-v8a/`)

All libraries are packaged with `useLegacyPackaging = true` (which injects `android:extractNativeLibs="true"`) for direct extraction into `nativeLibraryDir`, compiled with C11 + `-fno-plt -Wl,--gc-sections -Wl,--as-needed` and audited with `llvm-readelf -l/-d` (**100% 16 KB `0x4000` aligned**, minimal `DT_NEEDED`, `pageSizeCompat=0` on Android 17):

| Library | Size | Alignment | Role |
|---|---:|---|---|
| `libvulkan_radeon.so` | 19.50 MB (`20,450,440` B) | 16 KB (`0x4000`) | Custom Mesa RADV `27.0.0-devel-lto-x540` (`1fb017b-x540`, `-O2` + ThinLTO, no 920 PGO, Build ID `463181f141285481a49512e26da63af5b6ea9586`) Vulkan 1.4.368 |
| `libradv_glxshim.so` | 22.58 KB (`23,120` B) | 16 KB (`0x4000`) | Native bootstrap (`VULKAN_PTR`, `/data/` cache & ICD init, host Kopper Zink discovery) & GLX/EGL proxy |
| `libradv_linkerhook.so` | 6.02 KB (`6,160` B) | 16 KB (`0x4000`) | Global namespace hook redirecting `vulkan.*.so` -> `libvulkan_radeon.so` |

*(OpenGL-over-Vulkan libraries `libEGL_mesa.so`, `libzink_dri.so`, `libglxshim.so`, `libglapi.so`, and `libcutils.so` are reused directly from Zalith Launcher 2's `$POJAV_NATIVEDIR` rather than duplicated inside the plugin APK.)*

## Environment Configuration

### Fixed Performance & Compatibility Variables

| Variable | Value | Purpose |
|---|---|---|
| `LIBGL_ES` | `3` | Configures the launcher's OpenGL ES bridge level (`opengles3_desktopgl`) |
| `MESA_LOADER_DRIVER_OVERRIDE` | `zink` | Forces Mesa EGL to load `libzink_dri.so` |
| `GALLIUM_DRIVER` | `zink` | Forces Gallium backend to Zink |
| `MESA_ANDROID_NO_KMS_SWRAST` | `1` | Prevents software rasterizer fallback |
| `MESA_SHADER_CACHE_MAX_SIZE` | `512M` | Large persistent shader cache in `<TMPDIR>/radv_xclipse540_cache_1fb017b_x540_v2` |
| `MESA_SHADER_CACHE_DISABLE` / `MESA_GLSL_CACHE_DISABLE` | `false` | Explicitly keeps both Mesa 27 (RADV BLAKE3) and Mesa 23 (Zink SHA-1) disk caches enabled |
| `MESA_GL_VERSION_OVERRIDE` | `4.6` | Exposes OpenGL 4.6 (Core & Compatibility Profiles) for Sodium / Iris Shaders |
| `MESA_GLSL_VERSION_OVERRIDE` | `460` | Exposes GLSL 4.60 |
| `force_glsl_extensions_warn` | `true` | Downgrades missing `#extension` directives in mod shaders from error to warning |
| `allow_higher_compat_version` | `true` | Improves compatibility with legacy OpenGL contexts |
| `allow_glsl_extension_directive_midshader` | `true` | Allows mid-shader `#extension` blocks used by Iris / OptiFine shader packs |
| `RADV_XCLIPSE_RBCLEAN` | `0` | Keeps full CB/DB cache flushes enabled across render passes to prevent stale/corrupted textures |
| `RADV_XCLIPSE_ALTRBS` | `1` | Restores alternate multi-RB tile distribution on Xclipse 540 for full pixel fillrate |
| `RADV_XCLIPSE_PERFMOD` | `4` | Sets Xclipse 540 default texture descriptor filtering mode matching `v1.9.0` stability |
| `RADV_XCLIPSE_FILTER3D` | `0` | Skips unnecessary 3D-texture software-filtering NIR pass (unused by Minecraft) for faster shader compiles |
| `RADV_XCLIPSE_TEX4K` | `0` | Keeps default 64 KB 2D texture swizzle (experimental 4 KB swizzle stays opt-in only) |
| `MESA_SHADER_CACHE_DIR` / `MESA_GLSL_CACHE_DIR` | `<TMPDIR>/radv_xclipse540_cache_1fb017b_x540_v2` | Exported at runtime by `libradv_glxshim.so`; RADV writes into `radv_xclipse_shader_cache/` and Zink into `mesa_shader_cache/` |
| `VK_ICD_FILENAMES` / `VK_DRIVER_FILES` | `<TMPDIR>/radv_icd.aarch64.json` | Exported at runtime by `libradv_glxshim.so` to point Khronos Vulkan loaders to `libvulkan_radeon.so` |

### Configurable Toggles in Zalith Launcher 2 UI

All 8 controls default to **OFF** (`toggle: false`, `check: false`, encoded explicitly in V2 JSON via `encodeDefaults = true`):

- **Enable Mesa GL multi-threading (`mesa_glthread=true`)** — Offloads OpenGL-to-Zink command translation to a second CPU thread (boosts CPU-bound OpenGL FPS; turn off if a mod conflicts).
- **Skip OpenGL error validation (`MESA_NO_ERROR=1`)** — Reduces per-draw CPU validation overhead in Kopper Zink OpenGL.
- **Variable-Rate Shading (`RADV_XCLIPSE_VRS` = `2x1` or `2x2`)** — Keeps full native sharpness when OFF; enable `2x1` (sharper) or `2x2` (faster heavy depth-tested fragment shaders).
- **Enable experimental `s_delay_alu` scheduling (`RADV_XCLIPSE_DELAY_ALU=1`)** — Opt-in test for RDNA 3 ALU stall hints on Xclipse 540.
- **Enable experimental `32x64` PBB binner (`RADV_XCLIPSE_PBB=1`)** — Opt-in test for asymmetric primitive binning instead of upstream RADV binning.
- **Force synchronous Zink submission (`ZINK_DEBUG=flushsync`)** — Forces synchronous Vulkan queue submissions in Kopper Zink if specific shader packs suffer frame-sync flicker.
- **Disable full DCC compression (`RADV_XCLIPSE_DCC=0`)** — Fullscreen + small-FBO DCC stay active by default; enable only if severe black/flickering textures persist.
- **Enable RADV Xclipse diagnostic logcat (`RADV_XCLIPSE_LOG=1`)** — Prints `[BUILD] Mesa 27.0.0-devel-lto-x540` and `[ARM]` runtime diagnostics to `logcat`.

## Installation & Setup

1. Download **`RADV-Xclipse540-v1.9.5-release.apk`** (custom `1fb017b-x540`, Pre-release) or **`RADV-Xclipse540-v1.9.0-release.apk`** (baseline `cc87fdf`, Pre-release) from **Releases** and install it on your Galaxy A56.
2. *(Optional)* Open the installed plugin app once to confirm `Native libs extracted: 3` in `nativeLibraryDir`.
3. Open **Zalith Launcher 2** -> **Settings** -> **Renderer** *(swipe-close and reopen ZL2 once after upgrading so V2 options refresh)*.
4. Select **`RADV Xclipse 540`**.
5. **Important:** Keep **SFPEW** disabled (SFPEW is meant for GLES wrappers like MobileGlues and hurts performance on Mesa OpenGL 4.6) and keep **Use System Vulkan Driver** turned **OFF** so Zalith Launcher 2 uses the `VULKAN_PTR` handle exported by this plugin.
6. Launch Minecraft. Both OpenGL/Zink (e.g., `1.17–26.1.2`) and Minecraft `26.3+` Native Vulkan (tested through `26.4`) automatically route through RADV Xclipse 540. *(Note: The first launch after upgrading builds a fresh `radv_xclipse540_cache_1fb017b_x540_v2` shader cache; subsequent launches run noticeably smoother once warm.)*

## Troubleshooting

- **Black or flickering textures:** Full CB/DB cache flushes (`RADV_XCLIPSE_RBCLEAN=0`), unsafe `memcmp` state-elision reverts, and separated RADV/Zink caches already eliminate the upstream `1fb017b` hazards by default. If a specific mod/shader pack still flickers, try enabling `Force synchronous Zink submission` (`ZINK_DEBUG=flushsync`) or `Disable full DCC compression` (`RADV_XCLIPSE_DCC=0`).
- **Extra FPS on CPU-bound OpenGL or heavy Iris Shaders:** Try enabling `Enable Mesa GL multi-threading` (`mesa_glthread=true`) and/or `Skip OpenGL error validation` (`MESA_NO_ERROR=1`) for OpenGL, or `Variable-Rate Shading` (`2x1` or `2x2`) for heavy Iris Shader packs.
- **Verify RADV is active:** Enable `Enable RADV Xclipse diagnostic logcat` (`RADV_XCLIPSE_LOG=1`) and run:
  ```bash
  adb logcat -d | grep -iE "RADV-|RADV_BUILD|RADV_ARM|zink"
  ```
  Look for `Activated RADV Xclipse 540 [1fb017b_x540_v2]`, `Redirecting sphal vulkan.samsung.so -> libvulkan_radeon.so`, and `[BUILD] Mesa 27.0.0-devel-lto-x540 (1fb017b-x540)`.
- **Force fallback to stock Samsung driver (debugging only):** Set `RADV_XCLIPSE_FORCE_SYSTEM=1` in custom environment variables (keeps RADV isolated without mixing stock driver caches).
- **Upgrading between Debug and Release APKs (or rolling back):** Uninstall the previous variant before installing a differently signed APK, and uninstall `v1.9.5` before downgrading to `v1.9.0`. After upgrading, swipe-close and reopen Zalith Launcher 2 once so it reloads the updated V2 UI options.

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
- **All Xclipse GPUs supported upstream by `radv-xclipse` v1.9.5 (`1fb017b`):** Xclipse 920 (S22), 530 (A55), 940 (S24), 540 (A56 / Tab S10 FE), 550 (A57), 950 (Z Flip7 / S26 FE), 960 (S26). *(Note: Ray tracing is broken on 950/960; hardware RT is absent on 530/540/550.)*

## Credits & Licenses

- **Plugin template & Gradle DSL:** [ZalithLauncher/RendererPlugin-v2](https://github.com/ZalithLauncher/RendererPlugin-v2)
- **Mesa RADV Xclipse driver (`libvulkan_radeon.so`):** [JimVulkan/radv-xclipse](https://github.com/JimVulkan/radv-xclipse) (MIT / Mesa; full third-party notices bundled in `app/src/main/assets/RADV_NOTICE.txt`)
- **Kopper Zink runtime (reused from host launcher):** [ZalithLauncher/ZalithLauncher2](https://github.com/ZalithLauncher/ZalithLauncher2)
- **Android linker namespace bypass & HAL hook design:** Inspired by [bylaws/libadrenotools](https://github.com/bylaws/libadrenotools) & [bylaws/liblinkernsbypass](https://github.com/bylaws/liblinkernsbypass)

Plugin wrapper code and configuration are released under the [MIT License](LICENSE). This project is not affiliated with Samsung, AMD, Mesa, or Mojang.
