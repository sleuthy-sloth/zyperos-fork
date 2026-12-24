package eu.depau.etchdroid.ui.theme

import android.app.Activity
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.SideEffect
import androidx.compose.ui.platform.LocalView
import androidx.core.view.WindowCompat
import com.zyperos.installer.ui.zyColorScheme
import com.zyperos.installer.ui.zyTypography

data class EtchDroidThemeScope(
    val darkTheme: Boolean,
    val dynamicColor: Boolean
)

/**
 * The writer's screens in ZyperOS's design: its colors (design/tools/designdef.py, com.zyperos.installer.ui)
 * in Beard or Salt & Pepper as the phone's theme says, and Lexend. No dynamic colors: the app
 * wears ZyperOS's, as the desktop installer does.
 */
@Composable
fun EtchDroidTheme(
    darkTheme: Boolean = isSystemInDarkTheme(),
    @Suppress("UNUSED_PARAMETER") dynamicColor: Boolean = false,
    content: @Composable EtchDroidThemeScope.() -> Unit
) {
    val view = LocalView.current
    if (!view.isInEditMode) {
        val currentWindow = (view.context as? Activity)?.window
            ?: throw Exception("Not in an activity - unable to get Window reference")
        SideEffect {
            WindowCompat.getInsetsController(currentWindow, view).apply {
                isAppearanceLightStatusBars = !darkTheme
                isAppearanceLightNavigationBars = !darkTheme
            }
        }
    }

    MaterialTheme(
        colorScheme = zyColorScheme(darkTheme),
        typography = zyTypography(),
        content = {
            EtchDroidThemeScope(darkTheme, false).content()
        }
    )
}
