# R8 / ProGuard rules for RADV Xclipse 540 Renderer Plugin (r8-analyzer compliant)

# Preserve line numbers for accurate Retrace without leaking source paths
-keepattributes SourceFile,LineNumberTable
-renamesourcefileattribute SourceFile

# Preserve native JNI method names if any native entry points are added
-keepclasseswithmembernames,includedescriptorclasses class * {
    native <methods>;
}

# Preserve Android @Keep annotated symbols explicitly
-keep @androidx.annotation.Keep class * { *; }
-keepclassmembers class * {
    @androidx.annotation.Keep *;
}
