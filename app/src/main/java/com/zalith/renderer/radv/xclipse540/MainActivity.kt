package com.zalith.renderer.radv.xclipse540

import android.app.Activity
import android.os.Build
import android.os.Bundle
import android.util.TypedValue
import android.view.WindowInsets
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import java.io.File

class MainActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        if (Build.VERSION.SDK_INT in Build.VERSION_CODES.R..Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
            @Suppress("DEPRECATION")
            window.setDecorFitsSystemWindows(false)
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            window.isNavigationBarContrastEnforced = false
        }

        val pad = TypedValue.applyDimension(
            TypedValue.COMPLEX_UNIT_DIP,
            20f,
            resources.displayMetrics
        ).toInt()

        val nativeDir = File(applicationInfo.nativeLibraryDir)
        val libs = nativeDir.listFiles { _, name -> name.endsWith(".so") }
            ?.map { it.name }
            ?.sorted()
            ?: emptyList()
        val requiredLibs = listOf(
            "libvulkan_radeon.so",
            "libradv_glxshim.so",
            "libradv_linkerhook.so"
        )
        val missingLibs = requiredLibs.filterNot { it in libs }
        val libStatus = if (missingLibs.isEmpty()) {
            "Native libs extracted: ${libs.size} (${libs.joinToString(", ")})\nPath: ${nativeDir.absolutePath}"
        } else {
            "WARNING: Missing ${missingLibs.joinToString(", ")} in ${nativeDir.absolutePath}"
        }

        val content = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
        }

        content.addView(TextView(this).apply {
            text = getString(R.string.app_name)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 20f)
        })

        content.addView(TextView(this).apply {
            text = "${getString(R.string.plugin_status_summary)}\n\n$libStatus"
            setPadding(0, pad / 2, 0, 0)
            setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)
        })

        val scroll = ScrollView(this).apply {
            clipToPadding = false
            setPadding(pad, pad, pad, pad)
            addView(content)
            setOnApplyWindowInsetsListener { view, insets ->
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                    val bars = insets.getInsets(
                        WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout()
                    )
                    view.setPadding(
                        pad + bars.left,
                        pad + bars.top,
                        pad + bars.right,
                        pad + bars.bottom
                    )
                    WindowInsets.CONSUMED
                } else {
                    @Suppress("DEPRECATION")
                    view.setPadding(
                        pad + insets.systemWindowInsetLeft,
                        pad + insets.systemWindowInsetTop,
                        pad + insets.systemWindowInsetRight,
                        pad + insets.systemWindowInsetBottom
                    )
                    insets
                }
            }
        }

        setContentView(scroll)
    }
}
