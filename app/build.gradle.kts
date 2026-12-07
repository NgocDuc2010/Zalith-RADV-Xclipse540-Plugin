import com.launchers_plugin.renderer.buildscript.RendererConfig
import com.launchers_plugin.renderer.buildscript.buildEnvs
import com.launchers_plugin.renderer.buildscript.buildJsonValue
import com.launchers_plugin.renderer.buildscript.legacyManifest
import com.launchers_plugin.renderer.buildscript.nativePath
import com.launchers_plugin.renderer.buildscript.renderer
import org.jetbrains.kotlin.gradle.dsl.JvmTarget
import java.util.Properties

val keystoreProps = Properties().apply {
    val f = rootProject.file("keystore.properties")
    if (f.isFile) f.inputStream().use { load(it) }
}
val releaseKeystorePath = System.getenv("RADV_KEYSTORE_PATH")
    ?: keystoreProps.getProperty("storeFile")
val releaseStorePassword = System.getenv("RADV_KEYSTORE_PASSWORD")
    ?: keystoreProps.getProperty("storePassword")
val releaseKeyAlias = System.getenv("RADV_KEY_ALIAS")
    ?: keystoreProps.getProperty("keyAlias")
val releaseKeyPassword = System.getenv("RADV_KEY_PASSWORD")
    ?: keystoreProps.getProperty("keyPassword")
val hasReleaseSigning = !releaseKeystorePath.isNullOrBlank() &&
    !releaseStorePassword.isNullOrBlank() &&
    !releaseKeyAlias.isNullOrBlank() &&
    !releaseKeyPassword.isNullOrBlank() &&
    file(releaseKeystorePath).isFile

plugins {
    id("com.launchers_plugin.renderer.dsl")
    alias(libs.plugins.android.application)
}

android {
    namespace = "com.zalith.renderer.radv.xclipse540"
    compileSdk = 35
    ndkVersion = "29.0.14206865"

    defaultConfig {
        applicationId = "com.zalith.renderer.radv.xclipse540"
        minSdk = 26
        targetSdk = 35
        versionCode = 190
        versionName = "1.9.0-xclipse540"

        ndk {
            abiFilters += "arm64-v8a"
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/jni/CMakeLists.txt")
            version = "3.31.6"
        }
    }

    buildFeatures {
        resValues = true
    }

    packaging {
        jniLibs {
            useLegacyPackaging = true
        }
    }

    signingConfigs {
        if (hasReleaseSigning) {
            create("release") {
                storeFile = file(releaseKeystorePath!!)
                storePassword = releaseStorePassword
                keyAlias = releaseKeyAlias
                keyPassword = releaseKeyPassword
                enableV1Signing = true
                enableV2Signing = true
                enableV3Signing = true
            }
        }
    }

    buildTypes {
        debug {
            isMinifyEnabled = false
        }
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            signingConfig = if (hasReleaseSigning) {
                signingConfigs.getByName("release")
            } else {
                signingConfigs.getByName("debug")
            }
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
        }
        configureEach {
            val pluginDisplayName = "RADV Xclipse 540 (Galaxy A56)"
            resValue("string", "app_name", pluginDisplayName)

            // Zalith Launcher 2 Renderer Plugin V2 config
            resValue("string", "config", buildJsonValue {
                renderer(
                    displayName = pluginDisplayName,
                    rendererId = "opengles3_desktopgl",
                    rendererGLPath = nativePath("libradv_glxshim.so"),
                    rendererEGLPath = nativePath("libEGL_mesa.so"),
                    dlopenLibPaths = listOf(
                        nativePath("libc++_shared.so"),
                        nativePath("libglapi.so"),
                        nativePath("libcutils.so"),
                        nativePath("libglxshim.so"),
                    ),
                    env = buildEnvs {
                        normal("LIBGL_ES", "3")
                        normal("LIBGL_DRIVERS_PATH", nativePath(""))
                        normal("MESA_LOADER_DRIVER_OVERRIDE", "zink")
                        normal("GALLIUM_DRIVER", "zink")
                        normal("MESA_ANDROID_NO_KMS_SWRAST", "1")
                        normal("RADV_PERFTEST", "gpl")
                        normal("MESA_SHADER_CACHE_MAX_SIZE", "512M")
                        normal("MESA_SHADER_CACHE_DISABLE", "false")
                        normal("MESA_GL_VERSION_OVERRIDE", "4.6")
                        normal("MESA_GLSL_VERSION_OVERRIDE", "460")
                        normal("force_glsl_extensions_warn", "true")
                        normal("allow_higher_compat_version", "true")
                        normal("allow_glsl_extension_directive_midshader", "true")
                        normal("VK_ICD_FILENAMES", nativePath("radv_icd.aarch64.json"))
                        normal("VK_DRIVER_FILES", nativePath("radv_icd.aarch64.json"))

                        toggleable(
                            key = "RADV_XCLIPSE_DCC",
                            value = "0",
                            toggle = false,
                            title = RendererConfig.MetaString("title_disable_dcc"),
                        )
                        toggleable(
                            key = "RADV_XCLIPSE_LOG",
                            value = "1",
                            toggle = false,
                            title = RendererConfig.MetaString("title_radv_log"),
                        )
                    },
                    minMCVer = null,
                    maxMCVer = null,
                )
            })

            // Driver Plugin metadata (Zalith / FCL custom Vulkan driver slot)
            manifestPlaceholders["driver"] = "RADV Xclipse 540 (Mesa 27.0.0-devel)"
            manifestPlaceholders["driverLib"] = "libvulkan_radeon.so"
            manifestPlaceholders["driverGpu"] = "any"

            // Legacy FCL / Zalith v1 renderer plugin compatibility
            manifestPlaceholders.putAll(legacyManifest {
                displayName = pluginDisplayName
                rendererName = pluginDisplayName
                rendererLib = "libradv_glxshim.so"
                eglLib = "/libEGL_mesa.so"
                minMCVer = ""
                maxMCVer = ""

                val commonEnv = linkedMapOf(
                    "POJAV_RENDERER" to "opengles3_desktopgl",
                    "DLOPEN" to "libc++_shared.so,libglapi.so,libcutils.so,libglxshim.so",
                    "LIBGL_ES" to "3",
                    "MESA_LOADER_DRIVER_OVERRIDE" to "zink",
                    "GALLIUM_DRIVER" to "zink",
                    "MESA_ANDROID_NO_KMS_SWRAST" to "1",
                    "RADV_PERFTEST" to "gpl",
                    "MESA_SHADER_CACHE_MAX_SIZE" to "512M",
                    "MESA_SHADER_CACHE_DISABLE" to "false",
                    "MESA_GL_VERSION_OVERRIDE" to "4.6",
                    "MESA_GLSL_VERSION_OVERRIDE" to "460",
                    "force_glsl_extensions_warn" to "true",
                    "allow_higher_compat_version" to "true",
                    "allow_glsl_extension_directive_midshader" to "true",
                )
                boatEnv { putAll(commonEnv) }
                pojavEnv { putAll(commonEnv) }
            })
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

kotlin {
    compilerOptions {
        jvmTarget.set(JvmTarget.JVM_17)
    }
}

dependencies {
    implementation(libs.androidx.annotation)
}
