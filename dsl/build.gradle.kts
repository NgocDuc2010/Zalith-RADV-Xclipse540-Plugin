plugins {
    `java-gradle-plugin`
    alias(libs.plugins.jetbrains.kotlin.jvm)
    alias(libs.plugins.kotlin.serialization)
}

group = "com.launchers_plugin.renderer"
version = "1.0.1"

dependencies {
    implementation(libs.kotlinx.serialization.json)
}

gradlePlugin {
    plugins {
        create("rendererPluginV2Dsl") {
            id = "com.launchers_plugin.renderer.dsl"
            implementationClass = "com.launchers_plugin.renderer.buildscript.RendererPlugin"
            displayName = "Renderer Plugin V2 DSL"
            description = "Gradle configuration DSL for Android Minecraft Java Edition launcher renderer plugins"
        }
    }
}
