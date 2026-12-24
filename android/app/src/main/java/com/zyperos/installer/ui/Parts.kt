package com.zyperos.installer.ui

import android.content.Context
import android.graphics.BitmapFactory
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.LocalIndication
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.scale
import androidx.compose.ui.graphics.vector.PathParser
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.zyperos.installer.Words
import org.json.JSONObject

/** Words drawn in the player's language */
@Composable
fun words(w: Words): String = w.resolve(LocalContext.current.resources)

/**
 * The page's marks (installer/ui/index.html's inline SVG, on a 24 box, stroked at 1.8), drawn
 * from the same path data
 */
object Glyphs {
    const val UPDATE = "M19 12a7 7 0 1 1-2.05-4.95M19 4.5V8h-3.5"
    const val ERASE = "M12 4 2.8 19.5h18.4z M12 10v4.5 M12 17v.2"
    const val DOWNLOAD = "M12 4v11m0 0-4.5-4.5M12 15l4.5-4.5M5 19.5h14"
    const val FILE = "M6 3.5h8l4 4v13H6z M14 3.5v4h4"
    const val PICO8 = "M6 3.5h12v17H6z M8.5 6.5h7v6h-7z M8.5 16h3"
    const val PORTMASTER = "M4 10h16v9.5H4z M4 10l2.5-4.5h11L20 10 M12 5.5V10 M9.5 14h5"
    const val CARD = "M7 3.5h8l3.5 3.5v13.5h-11.5z M10.5 6.5v3 M13 6.5v3"
    const val TICK = "m5 12 5 5 9-10"

    /** The empty box's and the review's card, on a 32 by 40 box */
    const val BIG_CARD = "M5 2h15l9 9v25a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2z M10 6v7M14 6v7M18 6v7"
}

/** An SVG path's stroke, on a [box]-wide view box, in [color] */
@Composable
fun Glyph(d: String, color: Color, size: Dp, box: Float = 24f, boxHeight: Float = box, width: Float = 1.8f) {
    val path = remember(d) { PathParser().parsePathString(d).toPath() }
    Canvas(Modifier.size(size, size * (boxHeight / box))) {
        val k = this.size.width / box
        scale(k, k, pivot = Offset.Zero) {
            drawPath(path, color, style = Stroke(width = width, cap = StrokeCap.Round, join = StrokeJoin.Round))
        }
    }
}

/** A row's mark: its glyph on raised, in a rounded square */
@Composable
fun Mark(d: String, z: ZyColors, ink: Color = z.textSoft, fill: Color = z.raised) {
    Box(
        Modifier
            .size(34.dp)
            .clip(RoundedCornerShape(Design.RADIUS_ROW.dp))
            .background(fill),
        contentAlignment = Alignment.Center,
    ) { Glyph(d, ink, 20.dp) }
}

/** A list of rows: the page's .list, a panel on surface with its frame */
@Composable
fun Panel(z: ZyColors, modifier: Modifier = Modifier, content: @Composable ColumnScope.() -> Unit) {
    Column(
        modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(Design.RADIUS_PANEL.dp))
            .background(z.surface)
            .border(BorderStroke(Design.FRAME.dp, z.edge), RoundedCornerShape(Design.RADIUS_PANEL.dp))
            .padding(6.dp),
        verticalArrangement = Arrangement.spacedBy(2.dp),
        content = content,
    )
}

/** A group's heading, in text-dim, over its list */
@Composable
fun GroupHead(text: String, z: ZyColors) {
    Text(
        text, color = z.textDim, fontFamily = Lexend, fontSize = Design.TYPE_META.sp,
        modifier = Modifier.padding(start = 2.dp, bottom = 8.dp),
    )
}

/** A step's own hint, under its lists */
@Composable
fun Hint(text: String, z: ZyColors, warn: Boolean = false, modifier: Modifier = Modifier) {
    Text(
        text, color = if (warn) z.warning else z.textDim, fontFamily = Lexend, fontSize = Design.TYPE_META.sp,
        modifier = modifier.padding(horizontal = 2.dp),
    )
}

/**
 * A row of a list, as the page's .row: its mark, its name in bold with a line under it, and a
 * value at its right end. The one that is [on] is the accent as a fill, as a focused row is on the
 * handheld; one that [erases] is warning's, its line in warning's color too. A dead row says why
 * in its own line, never hidden.
 */
@Composable
fun Choice(
    z: ZyColors,
    title: String,
    line: String? = null,
    value: String? = null,
    glyph: String? = null,
    on: Boolean = false,
    enabled: Boolean = true,
    erases: Boolean = false,
    warn: Boolean = false,
    onClick: (() -> Unit)? = null,
) {
    val fill = when {
        on && erases -> z.warning
        on -> z.accent
        else -> Color.Transparent
    }
    val onFill = if (erases) z.onWarning else z.onAccent
    val titleInk = when {
        on -> onFill
        !enabled -> z.textDim
        else -> z.text
    }
    val lineInk = when {
        on -> onFill.copy(alpha = if (erases) 1f else 0.8f)
        warn || erases -> z.warning
        else -> z.textDim
    }
    val source = remember { MutableInteractionSource() }
    Row(
        Modifier
            .fillMaxWidth()
            .pressed(source)
            .clip(RoundedCornerShape(Design.RADIUS_ROW.dp))
            .background(quickColor(fill, "fill"))
            .then(
                if (onClick != null) Modifier.clickable(source, LocalIndication.current, enabled = enabled, onClick = onClick)
                else Modifier
            )
            .heightIn(min = 48.dp)
            .padding(horizontal = 10.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        if (glyph != null) {
            val ink = when {
                on -> onFill
                erases -> z.warning
                else -> z.textSoft
            }
            Mark(glyph, z, quickColor(ink, "mark"), quickColor(if (on) onFill.copy(alpha = if (erases) 0.16f else 0.12f) else z.raised, "markFill"))
        }
        Column(Modifier.weight(1f)) {
            Text(title, color = quickColor(titleInk, "title"), fontFamily = Lexend, fontWeight = FontWeight.SemiBold, fontSize = Design.TYPE_MENU.sp)
            if (line != null) Text(line, color = quickColor(lineInk, "line"), fontFamily = Lexend, fontSize = Design.TYPE_META.sp)
        }
        if (!value.isNullOrEmpty()) {
            Text(value, color = quickColor(if (on) onFill else z.textDim, "value"), fontFamily = Lexend, fontSize = Design.TYPE_MENU.sp, maxLines = 1)
        }
    }
}

/** The page's buttons: raised with its frame, or the accent as a fill for the primary action, warning's when it erases */
@Composable
fun PageButton(
    z: ZyColors,
    text: String,
    go: Boolean = false,
    erases: Boolean = false,
    enabled: Boolean = true,
    modifier: Modifier = Modifier,
    onClick: () -> Unit,
) {
    val fill = when {
        go && !enabled -> z.raised
        go && erases -> z.warning
        go -> z.accent
        else -> z.raised
    }
    val ink = when {
        go && !enabled -> z.textDim
        go && erases -> z.onWarning
        go -> z.onAccent
        !enabled -> z.textDim
        else -> z.text
    }
    val frame = if (go && enabled) Color.Transparent else z.edge
    val source = remember { MutableInteractionSource() }
    Box(
        modifier
            .pressed(source)
            .clip(RoundedCornerShape(Design.RADIUS_ROW.dp))
            .background(quickColor(fill, "fill"))
            .border(BorderStroke(Design.FRAME.dp, quickColor(frame, "frame")), RoundedCornerShape(Design.RADIUS_ROW.dp))
            .clickable(source, LocalIndication.current, enabled = enabled, onClick = onClick)
            .heightIn(min = 44.dp)
            .padding(horizontal = 20.dp, vertical = 10.dp),
        contentAlignment = Alignment.Center,
    ) {
        Text(
            text, color = quickColor(ink, "ink"), fontFamily = Lexend, fontWeight = if (go) FontWeight.SemiBold else FontWeight.Normal,
            fontSize = Design.TYPE_MENU.sp, textAlign = TextAlign.Center,
        )
    }
}

/** A link: accent-ink words, no frame (the review's Change, the Systems step's All and None) */
@Composable
fun Link(z: ZyColors, text: String, enabled: Boolean = true, onClick: () -> Unit) {
    val source = remember { MutableInteractionSource() }
    Text(
        text, color = quickColor(if (enabled) z.accentInk else z.textDim.copy(alpha = 0.5f), "ink"), fontFamily = Lexend,
        fontSize = Design.TYPE_META.sp,
        modifier = Modifier
            .pressed(source)
            .clip(RoundedCornerShape(Design.RADIUS_ROW.dp))
            .clickable(source, LocalIndication.current, enabled = enabled, onClick = onClick)
            .padding(horizontal = 10.dp, vertical = 8.dp),
    )
}

/** A box to tick: the accent with the track's tick when on, or [tint] for the review's erase */
@Composable
fun Tick(z: ZyColors, on: Boolean, tint: Color = z.accent, ink: Color = z.onAccent) {
    Box(
        Modifier
            .size(20.dp)
            .clip(RoundedCornerShape(5.dp))
            .background(if (on) tint else z.surface)
            .border(BorderStroke(Design.FRAME.dp, if (on) Color.Transparent else z.edge), RoundedCornerShape(5.dp)),
        contentAlignment = Alignment.Center,
    ) { if (on) Glyph(Glyphs.TICK, ink, 13.dp, width = 3f) }
}

/** A numbered ring on the track, or the write's step's circle */
@Composable
fun Ring(z: ZyColors, now: Boolean, done: Boolean, bad: Boolean, number: String?, size: Dp = 24.dp) {
    val fill = when {
        now -> z.accent
        else -> Color.Transparent
    }
    val frame = when {
        now -> Color.Transparent
        bad -> z.warning
        done -> z.accentInk
        else -> z.edge
    }
    Box(
        Modifier
            .size(size)
            .clip(CircleShape)
            .background(quickColor(fill, "fill"))
            .border(BorderStroke(Design.FRAME.dp, quickColor(frame, "frame")), CircleShape),
        contentAlignment = Alignment.Center,
    ) {
        when {
            done && !now -> Glyph(Glyphs.TICK, if (bad) z.warning else z.accentInk, 13.dp, width = 3f)
            number != null -> Text(
                number, color = quickColor(if (now) z.onAccent else if (bad) z.warning else z.textDim, "number"),
                fontFamily = Lexend, fontSize = 11.5.sp,
            )
        }
    }
}

/**
 * The handhelds' posters on the Handheld step, to scale with each other as the page has them:
 * the site's own (site/devices.json and the posters in design/handhelds/models, which the build
 * puts in the app's assets/3d). Each poster's frame is [Poster.frameMm] tall, its body
 * [Poster.bodyMm]; a handheld with no poster there has its name only.
 */
class Posters(private val byId: Map<String, Poster>) {
    class Poster(val image: ImageBitmap, val frameMm: Float, val ratio: Float, val bodyMm: Pair<Float, Float>)

    operator fun get(id: String): Poster? = byId[id]

    companion object {
        fun load(context: Context): Posters {
            val assets = context.assets
            val list = JSONObject(assets.open("3d/devices.json").bufferedReader().use { it.readText() }).getJSONArray("devices")
            val out = mutableMapOf<String, Poster>()
            for (i in 0 until list.length()) {
                val d = list.getJSONObject(i)
                val model = d.getJSONObject("model")
                val px = model.getJSONArray("poster_px")
                val body = d.getJSONArray("size_mm")
                val bitmap = assets.open("3d/" + model.getString("poster")).use { BitmapFactory.decodeStream(it) } ?: continue
                out[d.getString("id")] = Poster(
                    bitmap.asImageBitmap(), model.getDouble("frame_mm").toFloat(),
                    px.getDouble(0).toFloat() / px.getDouble(1).toFloat(),
                    body.getDouble(0).toFloat() to body.getDouble(1).toFloat(),
                )
            }
            return Posters(out)
        }
    }
}

/**
 * Zyper, for the moment that matters (the finished screen): the page's own pixel art
 * (res/web/zyper*.svg, which the build puts in the app's assets/zyper), each path in its fill
 */
class Zyper(private val paths: List<Pair<Color, Path>>, val width: Float, val height: Float) {
    @Composable
    fun Draw(size: Dp, modifier: Modifier = Modifier) {
        Canvas(modifier.size(size, size * (height / width))) {
            val k = this.size.width / width
            scale(k, k, pivot = Offset.Zero) {
                for ((c, p) in paths) drawPath(p, c)
            }
        }
    }

    companion object {
        private val PATH = Regex("""<path fill="#([0-9a-fA-F]{6})" d="([^"]+)"""")
        private val VIEW = Regex("""viewBox="0 0 ([0-9.]+) ([0-9.]+)"""")

        fun load(context: Context, name: String): Zyper {
            val svg = context.assets.open("zyper/$name.svg").bufferedReader().use { it.readText() }
            val view = VIEW.find(svg)!!.groupValues
            val paths = PATH.findAll(svg).map {
                Color(0xFF000000 or it.groupValues[1].toLong(16)) to PathParser().parsePathString(it.groupValues[2]).toPath()
            }.toList()
            return Zyper(paths, view[1].toFloat(), view[2].toFloat())
        }
    }
}
