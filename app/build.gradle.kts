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
        minSdk = 34
        targetSdk = 35
        versionCode = 196
        versionName = "1.9.5-x540"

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

    dependenciesInfo {
        includeInApk = false
        includeInBundle = false
    }

    packaging {
        jniLibs {
            useLegacyPackaging = true
        }
        resources {
            excludes += listOf(
                "kotlin/**",
                "META-INF/*.version",
                "DebugProbesKt.bin"
            )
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
            val pluginDisplayName = "RADV Xclipse 540"
            resValue("string", "app_name", pluginDisplayName)

            // Zalith Launcher 2 Renderer Plugin V2 config
            resValue("string", "config", buildJsonValue {
                renderer(
                    displayName = pluginDisplayName,
                    rendererId = "opengles3_desktopgl",
                    rendererGLPath = nativePath("libradv_glxshim.so"),
                    rendererEGLPath = "libEGL_mesa.so",
                    dlopenLibPaths = emptyList(),
                    env = buildEnvs {
                        normal("LIBGL_ES", "3")
                        normal("MESA_LOADER_DRIVER_OVERRIDE", "zink")
                        normal("GALLIUM_DRIVER", "zink")
                        normal("MESA_ANDROID_NO_KMS_SWRAST", "1")
                        normal("MESA_SHADER_CACHE_MAX_SIZE", "512M")
                        normal("MESA_SHADER_CACHE_DISABLE", "false")
                        normal("MESA_GLSL_CACHE_DISABLE", "false")
                        normal("MESA_GL_VERSION_OVERRIDE", "4.6")
                        normal("MESA_GLSL_VERSION_OVERRIDE", "460")
                        normal("force_glsl_extensions_warn", "true")
                        normal("allow_higher_compat_version", "true")
                        normal("allow_glsl_extension_directive_midshader", "true")
                        normal("RADV_XCLIPSE_RBCLEAN", "0")
                        normal("RADV_XCLIPSE_ALTRBS", "1")
                        normal("RADV_XCLIPSE_PERFMOD", "4")
                        normal("RADV_XCLIPSE_FILTER3D", "0")
                        normal("RADV_XCLIPSE_TEX4K", "0")

                        toggleable(
                            key = "mesa_glthread",
                            value = "true",
                            toggle = false,
                            title = RendererConfig.MetaString("title_glthread"),
                        )
                        toggleable(
                            key = "MESA_NO_ERROR",
                            value = "1",
                            toggle = false,
                            title = RendererConfig.MetaString("title_mesa_no_error"),
                        )
                        selectable(
                            key = "RADV_XCLIPSE_VRS",
                            items = RendererConfig.EnvItems(
                                defaultValue = "2x2",
                                values = listOf("2x1", "2x2"),
                            ),
                            check = false,
                            title = RendererConfig.MetaString("title_vrs"),
                        )
                        toggleable(
                            key = "RADV_XCLIPSE_DELAY_ALU",
                            value = "1",
                            toggle = false,
                            title = RendererConfig.MetaString("title_enable_delay_alu"),
                        )
                        toggleable(
                            key = "RADV_XCLIPSE_PBB",
                            value = "1",
                            toggle = false,
                            title = RendererConfig.MetaString("title_enable_pbb"),
                        )
                        toggleable(
                            key = "ZINK_DEBUG",
                            value = "flushsync",
                            toggle = false,
                            title = RendererConfig.MetaString("title_zink_flushsync"),
                        )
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

            // Legacy FCL / Zalith v1 renderer plugin compatibility
            manifestPlaceholders.putAll(legacyManifest {
                displayName = pluginDisplayName
                rendererName = pluginDisplayName
                rendererLib = "/libradv_glxshim.so"
                eglLib = "libEGL_mesa.so"
                minMCVer = ""
                maxMCVer = ""

                val commonEnv = linkedMapOf(
                    "POJAV_RENDERER" to "opengles3_desktopgl",
                    "LIBGL_ES" to "3",
                    "MESA_LOADER_DRIVER_OVERRIDE" to "zink",
                    "GALLIUM_DRIVER" to "zink",
                    "MESA_ANDROID_NO_KMS_SWRAST" to "1",
                    "MESA_SHADER_CACHE_MAX_SIZE" to "512M",
                    "MESA_SHADER_CACHE_DISABLE" to "false",
                    "MESA_GLSL_CACHE_DISABLE" to "false",
                    "MESA_GL_VERSION_OVERRIDE" to "4.6",
                    "MESA_GLSL_VERSION_OVERRIDE" to "460",
                    "force_glsl_extensions_warn" to "true",
                    "allow_higher_compat_version" to "true",
                    "allow_glsl_extension_directive_midshader" to "true",
                    "RADV_XCLIPSE_RBCLEAN" to "0",
                    "RADV_XCLIPSE_ALTRBS" to "1",
                    "RADV_XCLIPSE_PERFMOD" to "4",
                    "RADV_XCLIPSE_FILTER3D" to "0",
                    "RADV_XCLIPSE_PBB" to "0",
                    "RADV_XCLIPSE_DELAY_ALU" to "0",
                    "RADV_XCLIPSE_TEX4K" to "0",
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
