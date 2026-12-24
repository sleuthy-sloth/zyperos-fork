package com.zyperos.installer.ui

import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.CubicBezierEasing
import androidx.compose.animation.core.FiniteAnimationSpec
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.interaction.InteractionSource
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.ColorScheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.Immutable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.composed
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import eu.depau.etchdroid.R

/** Lexend in its two weights, the launcher's and the desktop installer's (design/fonts) */
val Lexend = FontFamily(
    Font(R.font.lexend_regular, FontWeight.Normal),
    Font(R.font.lexend_semibold, FontWeight.SemiBold),
)

/** One theme's colors (Design.kt's, from design/tools/designdef.py) as Compose colors */
@Immutable
class ZyColors(p: DesignPalette, dark: Boolean) {
    val ground = Color(p.ground)
    val surface = Color(p.surface)
    val raised = Color(p.raised)
    val edge = Color(p.edge)
    val track = Color(p.track)
    val text = Color(p.text)
    val textSoft = Color(p.textSoft)
    val textDim = Color(p.textDim)
    val accent = Color(p.accent)
    val onAccent = Color(p.onAccent)
    val accentInk = Color(p.accentInk)
    val warning = Color(p.warning)
    val ink = Color(p.ink)

    /** Text on warning as a fill (the erase's choice and button): Beard's surface, Salt & Pepper's ground */
    val onWarning = if (dark) ground else surface

    companion object {
        val Light = ZyColors(Design.light, false)
        val Dark = ZyColors(Design.dark, true)
    }
}

/**
 * Material's roles in ZyperOS's colors, for the screens drawn with Material's parts (the card's
 * check, the write and its errors), as the desktop installer's page wears them: the accent as the
 * fill of what is on, with on-accent on it; accent-ink for marks and progress (the fill's lime is
 * too light on Beard's ground); warning for what erases and what went wrong.
 */
fun zyColorScheme(dark: Boolean): ColorScheme {
    val z = if (dark) ZyColors.Dark else ZyColors.Light
    // Text on accent-ink and on warning as a fill: Beard's surface, Salt & Pepper's ground (the
    // desktop installer's on-warning)
    val onFill = if (dark) z.ground else z.surface
    val onPrimary = if (dark) z.onAccent else onFill
    return if (dark) {
        darkColorScheme(
            primary = z.accentInk, onPrimary = onPrimary,
            primaryContainer = z.accent, onPrimaryContainer = z.onAccent, inversePrimary = z.accent,
            secondary = z.textSoft, onSecondary = onFill,
            secondaryContainer = z.raised, onSecondaryContainer = z.text,
            tertiary = z.textSoft, onTertiary = onFill,
            tertiaryContainer = z.raised, onTertiaryContainer = z.text,
            background = z.ground, onBackground = z.text,
            surface = z.surface, onSurface = z.text,
            surfaceVariant = z.raised, onSurfaceVariant = z.textSoft,
            surfaceTint = z.accentInk, inverseSurface = z.text, inverseOnSurface = z.ground,
            error = z.warning, onError = onFill,
            errorContainer = z.surface, onErrorContainer = z.warning,
            outline = z.edge, outlineVariant = z.track, scrim = z.ink,
        )
    } else {
        lightColorScheme(
            primary = z.accentInk, onPrimary = onPrimary,
            primaryContainer = z.accent, onPrimaryContainer = z.onAccent, inversePrimary = z.accent,
            secondary = z.textSoft, onSecondary = onFill,
            secondaryContainer = z.raised, onSecondaryContainer = z.text,
            tertiary = z.textSoft, onTertiary = onFill,
            tertiaryContainer = z.raised, onTertiaryContainer = z.text,
            background = z.ground, onBackground = z.text,
            surface = z.surface, onSurface = z.text,
            surfaceVariant = z.raised, onSurfaceVariant = z.textSoft,
            surfaceTint = z.accentInk, inverseSurface = z.text, inverseOnSurface = z.ground,
            error = z.warning, onError = onFill,
            errorContainer = z.surface, onErrorContainer = z.warning,
            outline = z.edge, outlineVariant = z.track, scrim = z.ink,
        )
    }
}

/** Material's type in Lexend */
fun zyTypography(): Typography {
    val t = Typography()
    fun l(s: TextStyle) = s.copy(fontFamily = Lexend)
    return Typography(
        displayLarge = l(t.displayLarge), displayMedium = l(t.displayMedium), displaySmall = l(t.displaySmall),
        headlineLarge = l(t.headlineLarge), headlineMedium = l(t.headlineMedium), headlineSmall = l(t.headlineSmall),
        titleLarge = l(t.titleLarge), titleMedium = l(t.titleMedium), titleSmall = l(t.titleSmall),
        bodyLarge = l(t.bodyLarge), bodyMedium = l(t.bodyMedium), bodySmall = l(t.bodySmall),
        labelLarge = l(t.labelLarge), labelMedium = l(t.labelMedium), labelSmall = l(t.labelSmall),
    )
}

// ---- motion: the desktop page's (installer/ui/style.css), on DESIGN.md 8's tokens ------------
//
// Compose scales every animation by the phone's animator duration scale, so with Remove
// animations on they end at once, as the page's do under prefers-reduced-motion.

/** DESIGN.md 8.1's out: quintic ease-out, as the page's --out */
val EaseOut = CubicBezierEasing(Design.CURVE_OUT[0], Design.CURVE_OUT[1], Design.CURVE_OUT[2], Design.CURVE_OUT[3])

/** quick (120 ms, out): a fill, a ring or a word's color changing, as the page's buttons */
fun <T> quick(): FiniteAnimationSpec<T> = tween(Design.T_QUICK, easing = EaseOut)

/** A color that changes in quick */
@Composable
fun quickColor(target: Color, label: String): Color = animateColorAsState(target, quick(), label = label).value

/**
 * A control pressed: 98% of its size in press (80 ms, out), as the page's button:active. It
 * follows [source], the interaction source its clickable is given
 */
fun Modifier.pressed(source: InteractionSource): Modifier = composed {
    val down by source.collectIsPressedAsState()
    val k by animateFloatAsState(if (down) 0.98f else 1f, tween(Design.T_PRESS, easing = EaseOut), label = "press")
    graphicsLayer { scaleX = k; scaleY = k }
}

/**
 * A step coming in, as the page's .step does each time one shows: from nothing and 4 dp low to
 * where it is, in move (160 ms, out). A new [key] comes in again. The step's parts (its question,
 * its rows, its cards) go one under the other in a column of the whole width, as they did
 * before the step moved in: a box would draw them all from its top left, over each other
 */
@Composable
fun StepIn(key: Any, content: @Composable () -> Unit) {
    key(key) {
        val a = remember { Animatable(0f) }
        LaunchedEffect(Unit) { a.animateTo(1f, tween(Design.T_MOVE, easing = EaseOut)) }
        Column(Modifier.fillMaxWidth().graphicsLayer { alpha = a.value; translationY = (1f - a.value) * 4.dp.toPx() }) { content() }
    }
}
