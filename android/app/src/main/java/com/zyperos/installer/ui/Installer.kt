package com.zyperos.installer.ui

import androidx.compose.foundation.BorderStroke
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.CubicBezierEasing
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.LocalIndication
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.runtime.getValue
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.requiredSize
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.ScrollState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Info
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.zyperos.installer.Action
import com.zyperos.installer.Finished
import com.zyperos.installer.NOT_SURE
import com.zyperos.installer.Pages
import com.zyperos.installer.Plan
import com.zyperos.installer.Res
import com.zyperos.installer.Screen
import com.zyperos.installer.Sentences
import com.zyperos.installer.Source
import com.zyperos.installer.Stage
import com.zyperos.installer.Step
import com.zyperos.installer.UiState
import com.zyperos.installer.UpdateKind
import com.zyperos.installer.UpdateView
import com.zyperos.installer.Words
import com.zyperos.installer.chipOf
import com.zyperos.installer.megabytes
import com.zyperos.installer.size
import eu.depau.etchdroid.R

/** What the pages' controls do: the view model's, or nothing in a picture of a page */
interface Actions {
    fun device(id: String) {}
    fun card(key: String) {}
    fun action(a: Action) {}
    fun board(id: String) {}
    fun panel(id: String) {}
    fun motor() {}
    fun release() {}
    fun file() {}
    fun system(tag: String) {}
    fun allSystems(apps: Boolean, on: Boolean) {}
    fun tick(on: Boolean) {}
    fun next() {}
    fun back() {}
    fun go(step: Step) {}
    fun stop() {}
    fun finished(ok: Boolean) {}
    fun about() {}
    fun update() {}
}

private val PAD = 16.dp

/**
 * The installer, as the desktop installer's page is laid out: its header, the track, the step
 * on screen with Back and Next under it; or the write, or how it ended. A pure picture of
 * [s]: the screenshot test draws it from made-up states, as the page's demo() does.
 */
@Composable
fun InstallerScreen(
    s: UiState, pages: Pages, z: ZyColors, act: Actions, version: String, posters: Posters?,
    update: UpdateView? = null,
) {
    Column(
        Modifier
            .fillMaxSize()
            .background(z.ground)
    ) {
        // Never during a write, as the page's chip is hidden on the working screen
        val chip = update.takeIf { s.screen != Screen.WORKING }
        Header(z, version, act, chip)
        chip?.note?.let { UpdateNote(z, it) }
        when (s.screen) {
            Screen.MAIN -> {
                Track(s, pages, z, act)
                // Each step starts at its top, as the page's does
                val scroll = remember(s.step) { ScrollState(0) }
                Column(
                    Modifier
                        .weight(1f)
                        .fillMaxWidth()
                        .verticalScroll(scroll)
                        .padding(horizontal = PAD, vertical = 4.dp)
                ) {
                    StepIn(s.step) { StepPage(s, pages, z, act, posters) }
                }
                Bottom(s, pages, z, act)
            }
            Screen.WORKING -> {
                WriteTrack(z, pages.flow(s))
                s.work?.let { Working(z, workingOf(it.plan, it.stage, it.done, it.total, it.stopping), act) }
            }
            Screen.FINISHED -> {
                WriteTrack(z, pages.flow(s))
                s.finished?.let { FinishedScreen(z, it, act) }
            }
        }
    }
}

/**
 * The lockup, the product's name and the app's version, and the way to the app's notices. A
 * newer app's chip takes the version's place while it shows ([update]); the product's name is
 * cut short first when a narrow phone has no room for both
 */
@Composable
fun Header(z: ZyColors, version: String, act: Actions, update: UpdateView? = null) {
    // Drawn at the 40 dp it is shown at (design/export), so each of Zyper's cells is whole pixels
    val lockup = painterResource(R.drawable.zyper_lockup_small)
    BoxWithConstraints(Modifier.fillMaxWidth()) {
    // What the chip may take: the row less the lockup, the notices' button and the gaps, so a
    // long chip is cut short before it pushes the button out
    val room = (maxWidth - PAD - 4.dp - 40.dp * (lockup.intrinsicSize.width / lockup.intrinsicSize.height) - 48.dp - 20.dp)
        .coerceAtLeast(0.dp)
    Row(
        Modifier.padding(start = PAD, end = 4.dp, top = 12.dp, bottom = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Image(
            painter = lockup,
            contentDescription = "ZyperOS",
            contentScale = ContentScale.Fit,
            modifier = Modifier.height(40.dp),
        )
        Text(
            stringResource(R.string.zy_product), color = z.textDim, fontFamily = Lexend, fontSize = Design.TYPE_LABEL.sp,
            maxLines = 1, overflow = TextOverflow.Ellipsis,
            modifier = Modifier.padding(start = 12.dp, top = 6.dp).weight(1f),
        )
        if (update != null) {
            UpdateChip(z, update, act, Modifier.padding(start = 8.dp, top = 6.dp).widthIn(max = room))
        } else {
            Text(version, color = z.textDim, fontFamily = Lexend, fontSize = Design.TYPE_META.sp, modifier = Modifier.padding(top = 6.dp))
        }
        IconButton(onClick = { act.about() }) {
            Icon(Icons.Outlined.Info, contentDescription = stringResource(R.string.about), tint = z.textSoft)
        }
    }
    }
}

/**
 * A newer app: the page's chip (style.css, .chip), in the header in the version's place. Surface
 * with accent-ink words; the accent as a fill once it is ready to install, as the primary action
 * is; a line under the words while it downloads; warning's color when it didn't work
 */
@Composable
fun UpdateChip(z: ZyColors, v: UpdateView, act: Actions, modifier: Modifier = Modifier) {
    val busy = v.kind == UpdateKind.DOWNLOADING || v.kind == UpdateKind.INSTALLING
    val ready = v.kind == UpdateKind.READY
    val ink = when {
        busy -> z.textSoft
        ready -> z.onAccent
        v.kind == UpdateKind.FAILED -> z.warning
        else -> z.accentInk
    }
    val line = if (v.kind == UpdateKind.DOWNLOADING) v.part ?: 0f else null
    Box(
        modifier
            .clip(RoundedCornerShape(Design.RADIUS_CHIP.dp))
            .background(if (ready) z.accent else z.surface)
            .drawWithContent {
                drawContent()
                if (line != null) {
                    val h = 2.dp.toPx()
                    drawRect(z.accentInk, topLeft = Offset(0f, size.height - h), size = Size(size.width * line, h))
                }
            }
            .clickable(enabled = !busy) { act.update() }
            .padding(horizontal = 10.dp, vertical = 4.dp),
    ) {
        Text(
            words(chipOf(v)), color = ink, fontFamily = Lexend, fontSize = Design.TYPE_META.sp,
            fontWeight = if (ready) FontWeight.SemiBold else FontWeight.Normal, maxLines = 1, overflow = TextOverflow.Ellipsis,
        )
    }
}

/** Why the chip says what it does, when that helps (a test build, another key, a write going on): a line under the header */
@Composable
fun UpdateNote(z: ZyColors, note: Words) {
    Text(
        words(note), color = z.textDim, fontFamily = Lexend, fontSize = Design.TYPE_META.sp, textAlign = TextAlign.End,
        modifier = Modifier.fillMaxWidth().padding(start = PAD, end = PAD, bottom = 4.dp),
    )
}

// ---- the track -------------------------------------------------------------------------------

/**
 * Each step that applies as a number in a ring and its name, joined by a line, then the write:
 * done ones in accent-ink with a tick (a tap goes back), the one on screen filled with the
 * accent. When the names don't fit on one line (a phone, the R36S's nine), only the one on
 * screen keeps its name, as the page's does in a narrow window
 */
@Composable
private fun Track(s: UiState, pages: Pages, z: ZyColors, act: Actions) {
    val steps = pages.track(s)
    val at = steps.indexOf(s.step)
    val names = steps.map { stringResource(it.track) } + stringResource(R.string.zy_track_write)
    val ok = steps.map { it.ordinal <= s.reached && pages.problem(s, it) == null }
    val measurer = rememberTextMeasurer()
    val style = TextStyle(fontFamily = Lexend, fontSize = Design.TYPE_META.sp, fontWeight = FontWeight.SemiBold)
    BoxWithConstraints(Modifier.fillMaxWidth().padding(start = PAD, end = PAD, top = 2.dp, bottom = 12.dp)) {
        val density = LocalDensity.current
        val widths = with(density) { names.map { measurer.measure(it, style).size.width.toDp() } }
        // Every name when they fit on one line; else only the one on screen; else, on a narrow
        // phone with the R36S's nine, none: the step's own question says where you are
        val n = names.size
        val full = widths.fold(0.dp) { a, w -> a + 26.dp + 6.dp + w + 6.dp } + 16.dp * (n - 1)
        val tight = 26.dp * n + 6.dp * (n - 1) + 12.dp + (widths.getOrNull(at) ?: 0.dp)
        val tightNow = full > maxWidth
        val bare = tight > maxWidth
        Row(verticalAlignment = Alignment.CenterVertically) {
            names.forEachIndexed { i, name ->
                val now = i == at
                val isWrite = i == steps.size
                val done = !isWrite && i != at && ok[i]
                val bad = !isWrite && i < at && !ok[i]
                val open = !isWrite && i != at && (i < at || (steps[i].ordinal <= s.reached && ok.take(i).all { it }))
                if (i > 0) {
                    Box(
                        Modifier
                            .padding(horizontal = if (tightNow) 1.dp else 3.dp)
                            .width(if (tightNow) 4.dp else 10.dp)
                            .height(Design.FRAME.dp)
                            .background(quickColor(if (i - 1 < ok.size && ok[i - 1] && i - 1 != at) z.accentInk else z.edge, "joiner"))
                    )
                }
                Row(
                    Modifier
                        .clip(RoundedCornerShape(50))
                        .clickable(enabled = open) { act.go(steps[i]) }
                        .padding(start = 2.dp, end = if ((tightNow && !now) || bare) 2.dp else 8.dp, top = 2.dp, bottom = 2.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(6.dp),
                ) {
                    Ring(z, now, done, bad, (i + 1).toString(), size = 22.dp)
                    if (!bare && (!tightNow || now)) {
                        Text(
                            name, maxLines = 1, fontFamily = Lexend, fontSize = Design.TYPE_META.sp,
                            fontWeight = if (now) FontWeight.SemiBold else FontWeight.Normal,
                            color = quickColor(
                                when {
                                    now -> z.text
                                    bad -> z.warning
                                    done -> z.textSoft
                                    else -> z.textDim
                                },
                                "name",
                            ),
                        )
                    }
                }
            }
        }
    }
}

/** The track through the write and after it: every step done, and the write */
@Composable
fun WriteTrack(z: ZyColors, steps: List<Step>) {
    Row(
        Modifier.fillMaxWidth().padding(start = PAD, end = PAD, top = 2.dp, bottom = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        steps.forEachIndexed { i, _ ->
            if (i > 0) Box(Modifier.padding(horizontal = 3.dp).width(6.dp).height(Design.FRAME.dp).background(z.accentInk))
            Box(Modifier.padding(start = 2.dp, end = 2.dp, top = 2.dp, bottom = 2.dp)) { Ring(z, false, true, false, null, size = 22.dp) }
        }
        if (steps.isNotEmpty()) Box(Modifier.padding(horizontal = 3.dp).width(6.dp).height(Design.FRAME.dp).background(z.accentInk))
        Row(
            Modifier.padding(start = 2.dp, end = 8.dp, top = 2.dp, bottom = 2.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(6.dp),
        ) {
            Ring(z, true, false, false, (steps.size + 1).toString(), size = 22.dp)
            Text(
                stringResource(R.string.zy_track_write), color = z.text, fontFamily = Lexend, fontWeight = FontWeight.SemiBold,
                fontSize = Design.TYPE_META.sp, maxLines = 1,
            )
        }
    }
}

// ---- the steps -------------------------------------------------------------------------------

/** The handheld chosen, beside each step's question after the Handheld step: its poster and its name */
private class Beside(val poster: Posters.Poster, val name: String)

private val LocalBeside = compositionLocalOf<Beside?> { null }

/** How big the handheld's poster is beside a step's question */
private val BESIDE = 74.dp

/**
 * A title's text: Material's text style, as all the app's text has it, with the line Material
 * gives a heading of its size (headlineSmall's, at 24 sp) rather than its 24 sp body line, which
 * would close up a title of two lines
 */
@Composable
fun titleLine() = MaterialTheme.typography.headlineSmall.lineHeight

/**
 * The question the step asks, and a line under it; after the Handheld step, the handheld chosen
 * beside it, small, as the desktop page has its model in a column of its own
 */
@Composable
private fun Head(title: String, sub: String?, z: ZyColors) {
    val beside = LocalBeside.current
    Row(
        Modifier.padding(start = 2.dp, end = 2.dp, top = 4.dp, bottom = 18.dp),
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Column(Modifier.weight(1f)) {
            Text(
                title, color = z.text, fontFamily = Lexend, fontWeight = FontWeight.SemiBold, fontSize = Design.TYPE_TITLE.sp,
                lineHeight = titleLine(),
            )
            if (sub != null) {
                Text(sub, color = z.textDim, fontFamily = Lexend, fontSize = Design.TYPE_META.sp, modifier = Modifier.padding(top = 4.dp))
            }
        }
        if (beside != null) {
            Column(Modifier.width(BESIDE), horizontalAlignment = Alignment.CenterHorizontally) {
                Image(
                    bitmap = beside.poster.image, contentDescription = null, contentScale = ContentScale.Fit,
                    modifier = Modifier.size(BESIDE),
                )
                Text(
                    beside.name, color = z.textDim, fontFamily = Lexend, fontSize = Design.TYPE_META.sp,
                    textAlign = TextAlign.Center,
                )
            }
        }
    }
}

@Composable
private fun StepPage(s: UiState, pages: Pages, z: ZyColors, act: Actions, posters: Posters?) {
    val device = s.device.takeIf { s.step != Step.DEVICE }
    val beside = device?.let { d -> posters?.get(d)?.let { Beside(it, pages.deviceName(d)) } }
    CompositionLocalProvider(LocalBeside provides beside) {
        Steps(s, pages, z, act, posters)
    }
}

@Composable
private fun Steps(s: UiState, pages: Pages, z: ZyColors, act: Actions, posters: Posters?) {
    when (s.step) {
        Step.DEVICE -> DeviceStep(s, pages, z, act, posters)
        Step.CARD -> CardStep(s, pages, z, act)
        Step.ACTION -> ActionStep(s, pages, z, act)
        Step.BOARD -> BoardStep(s, pages, z, act)
        Step.SOURCE -> SourceStep(s, pages, z, act)
        Step.EXTRAS -> ExtrasStep(s, pages, z)
        Step.SYSTEMS -> SystemsStep(s, pages, z, act)
        Step.REVIEW -> ReviewStep(s, pages, z, act)
    }
}

/**
 * A card a handheld, each one the shared data has, In testing on those no release carries: its
 * picture to scale with the others, and its name under it. The one chosen is on, in the accent
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun DeviceStep(s: UiState, pages: Pages, z: ZyColors, act: Actions, posters: Posters?) {
    val onCard = pages.selected(s)?.card?.device
    val sub = when {
        onCard != null && !s.deviceByHand && onCard == s.device ->
            stringResource(R.string.zy_device_your_card, pages.deviceName(s.device))
        s.image != null && s.source == Source.FILE && pages.imageFor(s.image, s.device) ->
            stringResource(R.string.zy_device_your_file, s.image.name, pages.deviceName(s.device))
        else -> stringResource(R.string.zy_device_sub)
    }
    Head(stringResource(R.string.zy_device_title), sub, z)
    val handhelds = pages.data.handhelds
    BoxWithConstraints(Modifier.fillMaxWidth()) {
        val gap = 12.dp
        val columns = maxOf(1, ((maxWidth + gap) / (120.dp + gap)).toInt())
        val cell = (maxWidth - gap * (columns - 1)) / columns
        val picHeight = 200.dp
        // One scale for all, so they stand to scale with each other: as large as lets every body
        // fit its card's picture, a handheld wider than tall on a card two columns wide
        val shown = handhelds.mapNotNull { h -> posters?.get(h.id)?.let { h.id to it } }
        val tallest = shown.maxOfOrNull { it.second.bodyMm.second } ?: 1f
        val k = shown.minOfOrNull { (_, p) ->
            val span = if (p.bodyMm.first > p.bodyMm.second && columns > 1) 2 else 1
            val w = cell * span + gap * (span - 1)
            minOf((w - 28.dp) / p.bodyMm.first, (picHeight - 10.dp) / tallest)
        } ?: 1.dp
        FlowRow(horizontalArrangement = Arrangement.spacedBy(gap), verticalArrangement = Arrangement.spacedBy(gap)) {
            for (h in handhelds) {
                val p = posters?.get(h.id)
                val span = if (p != null && p.bodyMm.first > p.bodyMm.second && columns > 1) 2 else 1
                val on = s.device == h.id
                val source = remember { MutableInteractionSource() }
                Column(
                    Modifier
                        .width(cell * span + gap * (span - 1))
                        .pressed(source)
                        .clip(RoundedCornerShape(Design.RADIUS_PANEL.dp))
                        .background(z.surface)
                        .border(BorderStroke(Design.FRAME.dp, quickColor(if (on) z.accent else z.edge, "frame")), RoundedCornerShape(Design.RADIUS_PANEL.dp))
                        .clickable(source, LocalIndication.current) { act.device(h.id) },
                ) {
                    if (p != null) {
                        Box(
                            Modifier
                                .fillMaxWidth()
                                .padding(top = 12.dp)
                                .height(picHeight),
                            contentAlignment = Alignment.BottomCenter,
                        ) {
                            val fh = p.frameMm
                            val fw = fh * p.ratio
                            Image(
                                bitmap = p.image, contentDescription = null, contentScale = ContentScale.Fit,
                                modifier = Modifier
                                    .offset(y = k * (fh - p.bodyMm.second) / 2)
                                    .requiredSize(k * fw, k * fh),
                            )
                        }
                    }
                    Column(
                        Modifier
                            .fillMaxWidth()
                            .padding(top = if (p != null) 10.dp else 0.dp)
                            .background(if (on) z.accent else Color.Transparent)
                            .padding(start = 10.dp, end = 10.dp, top = 9.dp, bottom = 11.dp),
                        horizontalAlignment = Alignment.CenterHorizontally,
                    ) {
                        val ink = if (on) z.onAccent else z.text
                        val soft = if (on) z.onAccent.copy(alpha = 0.8f) else z.textDim
                        Text(h.name, color = ink, fontFamily = Lexend, fontWeight = FontWeight.SemiBold, fontSize = Design.TYPE_MENU.sp, textAlign = TextAlign.Center)
                        if (!h.released) Text(stringResource(R.string.zy_in_testing), color = soft, fontFamily = Lexend, fontSize = Design.TYPE_META.sp)
                        if (h.note.isNotEmpty()) Text(h.note, color = soft, fontFamily = Lexend, fontSize = Design.TYPE_META.sp)
                    }
                }
            }
        }
    }
    Spacer(Modifier.height(18.dp))
    Hint(stringResource(R.string.zy_credit), z)
}

/** The card readers plugged in, each with what its card has once it is read; with none, a box that says what to do */
@Composable
private fun CardStep(s: UiState, pages: Pages, z: ZyColors, act: Actions) {
    Head(stringResource(R.string.zy_card_title), if (s.readers.isEmpty()) null else stringResource(R.string.zy_card_sub), z)
    if (s.readers.isEmpty()) {
        Row(
            Modifier
                .fillMaxWidth()
                .border(BorderStroke(Design.FRAME.dp, z.edge), RoundedCornerShape(Design.RADIUS_PANEL.dp))
                .padding(horizontal = 20.dp, vertical = 18.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(16.dp),
        ) {
            Glyph(Glyphs.BIG_CARD, z.textDim, 28.dp, box = 32f, boxHeight = 40f, width = 2f)
            Column {
                Text(stringResource(R.string.zy_card_none_title), color = z.textSoft, fontFamily = Lexend, fontWeight = FontWeight.SemiBold, fontSize = Design.TYPE_MENU.sp)
                Text(stringResource(R.string.zy_card_none_what), color = z.textDim, fontFamily = Lexend, fontSize = Design.TYPE_META.sp)
            }
        }
        return
    }
    Panel(z) {
        for (r in s.readers) {
            val (line, warn) = pages.describe(r)
            Choice(
                z, words(pages.cardName(r)), words(line), r.card?.takeIf { !it.flashDrive }?.let { size(it.size) },
                Glyphs.CARD, on = r.key == s.cardKey, enabled = pages.choosable(r), warn = warn,
            ) { act.card(r.key) }
        }
    }
}

/** What to do: Update card where the card has ZyperOS for this handheld (else it says why not), Erase and install always */
@Composable
private fun ActionStep(s: UiState, pages: Pages, z: ZyColors, act: Actions) {
    val r = pages.selected(s)
    Head(
        stringResource(R.string.zy_action_title),
        r?.card?.let { words(pages.cardName(r)) + " · " + size(it.size) }, z,
    )
    val blocked = pages.updateBlocked(s, r)
    Panel(z) {
        Choice(
            z, stringResource(R.string.zy_update_card), blocked?.let { words(it) } ?: stringResource(R.string.zy_update_what),
            glyph = Glyphs.UPDATE, on = s.action == Action.UPDATE, enabled = blocked == null,
        ) { act.action(Action.UPDATE) }
        Choice(
            z, stringResource(R.string.zy_erase_install), stringResource(R.string.zy_erase_what),
            glyph = Glyphs.ERASE, on = s.action == Action.FRESH, erases = true,
        ) { act.action(Action.FRESH) }
    }
    Spacer(Modifier.height(8.dp))
    Hint(stringResource(R.string.zy_action_add_note), z)
}

/** The R36S's boards: the names printed on its boards, the most common first, then the rest, the clone boards, then each panel */
@Composable
private fun BoardStep(s: UiState, pages: Pages, z: ZyColors, act: Actions) {
    // A handheld whose units come with one of a few screen panels: its panels, no boards
    if (pages.panelRows(s).isNotEmpty()) return PanelStep(s, pages, z, act)
    Head(stringResource(R.string.zy_board_title, pages.deviceName(s.device)), stringResource(R.string.zy_board_sub), z)
    val r = pages.data.r36s
    val picked = pages.boardFor(s)
    for ((group, boards) in pages.boards(s).groupBy { it.group }) {
        Column(Modifier.padding(bottom = 14.dp)) {
            GroupHead(
                stringResource(
                    when (group) {
                        "common" -> R.string.zy_board_group_common
                        "other" -> R.string.zy_board_group_other
                        "clone" -> R.string.zy_board_group_clone
                        else -> R.string.zy_board_group_panel
                    }
                ), z,
            )
            if (group == "clone") Hint(stringResource(R.string.zy_board_clone_hint), z, modifier = Modifier.padding(bottom = 8.dp))
            Panel(z) {
                for (b in boards) {
                    val line = when {
                        b.id == NOT_SURE -> stringResource(R.string.zy_board_not_sure_desc, r.defaultPanel)
                        else -> null
                    }
                    val value = if (b.name.contains("panel", ignoreCase = true) || b.id == NOT_SURE || b.clone != null) null
                    else "panel " + (b.panel ?: r.defaultPanel)
                    val name = if (b.id == NOT_SURE) stringResource(R.string.zy_board_not_sure) else b.name
                    Choice(z, name, line, value, on = picked?.id == b.id) { act.board(b.id) }
                }
            }
        }
    }
    // An update that picks no board keeps the card's own lines
    val keeps = pages.keepsBoard(s)
    if (keeps) Hint(stringResource(R.string.zy_board_kept), z, modifier = Modifier.padding(bottom = 14.dp))
    // A rumble motor the owner added, beside a board that can take one (r36s.rs's MOTOR): off until chosen, and not with the card's own board kept
    if (!keeps && pages.motorFits(picked)) {
        Column(Modifier.padding(bottom = 14.dp)) {
            GroupHead(stringResource(R.string.zy_board_group_motor), z)
            Panel(z) {
                Choice(
                    z, stringResource(R.string.zy_motor_title),
                    stringResource(if (s.motor) R.string.zy_motor_on else R.string.zy_motor_off), on = s.motor,
                ) { act.motor() }
            }
        }
    }
    Hint(stringResource(R.string.zy_board_hint_black), z)
}

/** A handheld's screen panels, the card's own default first: each one's name and what its handheld's docs say tells it */
@Composable
private fun PanelStep(s: UiState, pages: Pages, z: ZyColors, act: Actions) {
    Head(stringResource(R.string.zy_panel_title, pages.deviceName(s.device)), stringResource(R.string.zy_panel_sub), z)
    val picked = pages.panelFor(s)
    Panel(z) {
        for (p in pages.panelRows(s)) Choice(z, p.name, p.what, null, on = picked?.id == p.id) { act.panel(p.id) }
    }
}

/** Which ZyperOS: the latest release, or an image file on the phone */
@Composable
private fun SourceStep(s: UiState, pages: Pages, z: ZyColors, act: Actions) {
    val rel = s.release
    val noImage = rel != null && s.device !in rel.devices
    Head(
        stringResource(R.string.zy_source_title),
        when {
            rel == null && s.releaseError != null -> stringResource(R.string.zy_source_sub_none)
            noImage -> stringResource(R.string.zy_source_sub_no_image, pages.deviceName(s.device))
            else -> stringResource(R.string.zy_source_sub)
        }, z,
    )
    Panel(z) {
        // A release candidate's or a test kit's app writes its own release (Releases.mine), named so
        Choice(
            z, if (rel?.own == true) stringResource(R.string.zy_zyperos_version, rel.version) else stringResource(R.string.zy_latest),
            when {
                rel == null -> s.releaseError?.let { words(it) } ?: stringResource(R.string.zy_looking_github)
                noImage -> stringResource(R.string.zy_release_has_none, pages.deviceName(s.device))
                else -> stringResource(R.string.zy_release_checked)
            },
            rel?.version?.takeIf { !rel.own }, Glyphs.DOWNLOAD, on = s.source == Source.RELEASE, enabled = rel != null || s.releaseError == null,
            warn = noImage && s.source == Source.RELEASE,
        ) { act.release() }
        val img = s.image
        val checking = s.imageChecking
        val (title, line, warn) = when {
            checking != null -> Triple(
                checking,
                if (s.imageTotal > 0) stringResource(R.string.zy_image_copying, megabytes(s.imageDone), megabytes(s.imageTotal))
                else stringResource(R.string.zy_image_checking),
                false,
            )
            s.imageError != null -> Triple(stringResource(R.string.zy_image_file), words(s.imageError), true)
            img != null -> Triple(
                img.name,
                stringResource(R.string.zy_image_for, pages.deviceName(img.device), size(img.size)),
                !pages.imageFor(img, s.device),
            )
            else -> Triple(stringResource(R.string.zy_image_file), stringResource(R.string.zy_image_what), false)
        }
        Choice(
            z, title, line,
            if (checking != null) null else stringResource(if (img != null) R.string.zy_change else R.string.zy_choose),
            Glyphs.FILE, on = s.source == Source.FILE, warn = warn && s.source == Source.FILE,
        ) { act.file() }
    }
}

/**
 * The extras the desktop installer adds (the player's PICO-8, PortMaster for use without
 * Wi-Fi): a phone can't, and the step says how they go on instead
 */
@Composable
private fun ExtrasStep(s: UiState, pages: Pages, z: ZyColors) {
    Head(stringResource(R.string.zy_extras_title), stringResource(R.string.zy_extras_sub), z)
    GroupHead("PICO-8", z)
    Panel(z) { Choice(z, stringResource(R.string.zy_pico8_title), stringResource(R.string.zy_pico8_phone), glyph = Glyphs.PICO8, enabled = false) }
    if (pages.handheld(s.device)?.ports == true) {
        Spacer(Modifier.height(14.dp))
        GroupHead("PortMaster", z)
        Panel(z) { Choice(z, stringResource(R.string.zy_pm_title), stringResource(R.string.zy_pm_phone), glyph = Glyphs.PORTMASTER, enabled = false) }
    }
}

/** An erase only: which systems the home shows, all on as they ship, a box each in the home's order */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun SystemsStep(s: UiState, pages: Pages, z: ZyColors, act: Actions) {
    Head(stringResource(R.string.zy_systems_title), stringResource(R.string.zy_systems_sub), z)
    val shown = pages.systemsFor(s.device)
    for (apps in listOf(false, true)) {
        val group = shown.filter { it.app == apps }
        val on = group.count { it.tag !in s.systemsOff }
        Column(Modifier.padding(bottom = 14.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.padding(start = 2.dp, bottom = 6.dp)) {
                Text(
                    stringResource(if (apps) R.string.zy_systems_apps else R.string.zy_systems_systems),
                    color = z.textDim, fontFamily = Lexend, fontSize = Design.TYPE_META.sp,
                )
                Text(
                    stringResource(R.string.zy_systems_count, on, group.size), color = z.textDim, fontFamily = Lexend,
                    fontSize = Design.TYPE_META.sp, modifier = Modifier.padding(start = 6.dp).weight(1f),
                )
                Link(z, stringResource(R.string.zy_all), enabled = on < group.size) { act.allSystems(apps, true) }
                Link(z, stringResource(R.string.zy_none), enabled = on > 0) { act.allSystems(apps, false) }
            }
            Panel(z) {
                BoxWithConstraints(Modifier.fillMaxWidth()) {
                    val columns = maxOf(1, (maxWidth / 150.dp).toInt())
                    val cell = maxWidth / columns
                    FlowRow {
                        for (sys in group) {
                            val off = sys.tag in s.systemsOff
                            Row(
                                Modifier
                                    .width(cell)
                                    .clip(RoundedCornerShape(Design.RADIUS_ROW.dp))
                                    .clickable { act.system(sys.tag) }
                                    .padding(horizontal = 8.dp, vertical = 6.dp),
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.spacedBy(10.dp),
                            ) {
                                Tick(z, !off)
                                Text(
                                    sys.name, color = if (off) z.textDim else z.text, fontFamily = Lexend,
                                    fontSize = Design.TYPE_META.sp,
                                )
                            }
                        }
                    }
                }
            }
        }
    }
    Hint(stringResource(R.string.zy_systems_hint), z)
}

/**
 * Before anything is written: the card by name and size, each choice with a way back to it,
 * what happens to the card, and for an erase a box to tick
 */
@Composable
private fun ReviewStep(s: UiState, pages: Pages, z: ZyColors, act: Actions) {
    val fresh = s.action == Action.FRESH
    Head(
        stringResource(if (fresh) R.string.zy_review_title_erase else R.string.zy_review_title_update),
        stringResource(R.string.zy_review_sub), z,
    )
    val r = pages.selected(s)
    val c = r?.card
    Row(
        Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(Design.RADIUS_ROW.dp))
            .background(z.raised)
            .padding(horizontal = 14.dp, vertical = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(14.dp),
    ) {
        Glyph(Glyphs.BIG_CARD, z.textDim, 28.dp, box = 32f, boxHeight = 40f, width = 2f)
        Column(Modifier.weight(1f)) {
            if (r == null || c == null) {
                Text(stringResource(R.string.zy_review_gone), color = z.text, fontFamily = Lexend, fontWeight = FontWeight.SemiBold, fontSize = Design.TYPE_MENU.sp)
                Text(stringResource(R.string.zy_review_gone_what), color = z.textDim, fontFamily = Lexend, fontSize = Design.TYPE_META.sp)
            } else {
                Text(words(pages.cardName(r)), color = z.text, fontFamily = Lexend, fontWeight = FontWeight.SemiBold, fontSize = Design.TYPE_MENU.sp)
                Text(words(pages.describe(r).first), color = z.textDim, fontFamily = Lexend, fontSize = Design.TYPE_META.sp)
            }
        }
        if (c != null) Text(size(c.size), color = z.text, fontFamily = Lexend, fontWeight = FontWeight.SemiBold, fontSize = Design.TYPE_LABEL.sp)
    }
    if (r == null || c == null) return
    val plan = pages.plan(s) ?: return
    Spacer(Modifier.height(12.dp))
    val zyperos = if (s.source == Source.FILE) s.image?.let { stringResource(R.string.zy_review_file, it.name) } ?: ""
    else stringResource(R.string.zy_review_release, s.release?.version ?: "")
    val rows = buildList {
        add(Triple(Step.DEVICE, R.string.zy_track_device, plan.deviceName + (plan.board?.let { " · " + pages.boardLabel(it) } ?: "")
            + (plan.keepBoard?.let { " · " + pages.boardLabel(it) } ?: "")
            + (plan.panel?.let { " · " + it.name } ?: "")
            + (if (plan.motor) " · " + stringResource(R.string.zy_review_motor_added) else "")))
        add(Triple(Step.ACTION, R.string.zy_track_action, stringResource(if (fresh) R.string.zy_erase_install else R.string.zy_update_card)))
        add(Triple(Step.SOURCE, R.string.zy_track_source, zyperos))
        add(Triple(Step.EXTRAS, R.string.zy_track_extras, stringResource(R.string.zy_none_extras)))
        if (pages.applies(s, Step.SYSTEMS)) {
            val all = pages.systemsFor(s.device).size
            val off = plan.systemsOff.size
            add(Triple(Step.SYSTEMS, R.string.zy_track_systems,
                if (off > 0) stringResource(R.string.zy_review_systems_some, all - off, all) else stringResource(R.string.zy_review_systems_all, all)))
        }
    }
    Panel(z) {
        for ((step, key, value) in rows) {
            Row(
                Modifier.fillMaxWidth().padding(start = 12.dp, top = 6.dp, bottom = 6.dp, end = 6.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(stringResource(key), color = z.textDim, fontFamily = Lexend, fontSize = Design.TYPE_META.sp, modifier = Modifier.width(92.dp))
                // Whole, on as many lines as it takes: nothing on the review is cut off
                Text(
                    value, color = z.text, fontFamily = Lexend, fontWeight = FontWeight.SemiBold, fontSize = Design.TYPE_MENU.sp,
                    modifier = Modifier.weight(1f),
                )
                Link(z, stringResource(R.string.zy_change)) { act.go(step) }
            }
        }
    }
    val version = if (s.source == Source.FILE) s.image?.name ?: "" else stringResource(R.string.zy_zyperos_version, s.release?.version ?: "")
    val kept = if (!plan.keeps) "" else " " + (plan.keepBoard?.let { stringResource(R.string.zy_review_board_kept_named, pages.boardLabel(it)) }
        ?: stringResource(R.string.zy_review_board_kept))
    val board = (plan.board?.let { " " + stringResource(R.string.zy_review_board, pages.boardLabel(it)) } ?: "") + kept +
        (plan.panel?.let { " " + stringResource(R.string.zy_review_panel, it.name) } ?: "") +
        (if (plan.motor) " " + stringResource(R.string.zy_review_motor) else "")
    val what = if (fresh) stringResource(R.string.zy_review_erase_what, version, plan.deviceName) + board
    else stringResource(R.string.zy_review_update_what, version) + board
    val ticked = s.eraseFor == pages.eraseKey(r)
    Column(
        Modifier
            .padding(top = 14.dp)
            .fillMaxWidth()
            .then(
                if (fresh) Modifier
                    .clip(RoundedCornerShape(Design.RADIUS_PANEL.dp))
                    .background(z.warning.copy(alpha = 0.06f))
                    .border(BorderStroke(Design.FRAME.dp, z.warning), RoundedCornerShape(Design.RADIUS_PANEL.dp))
                    .padding(start = 16.dp, end = 16.dp, top = 14.dp, bottom = 12.dp)
                else Modifier.padding(horizontal = 2.dp)
            )
    ) {
        Text(what, color = if (fresh) z.warning else z.textSoft, fontFamily = Lexend, fontSize = Design.TYPE_MENU.sp)
        if (fresh) {
            Row(
                Modifier
                    .padding(top = 10.dp)
                    .clip(RoundedCornerShape(Design.RADIUS_ROW.dp))
                    .clickable { act.tick(!ticked) }
                    .padding(vertical = 4.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(10.dp),
            ) {
                Tick(z, ticked, tint = z.warning, ink = z.onWarning)
                Text(
                    stringResource(R.string.zy_review_erase_tick, words(pages.cardName(r)), size(c.size)),
                    color = z.text, fontFamily = Lexend, fontWeight = FontWeight.SemiBold, fontSize = Design.TYPE_MENU.sp,
                )
            }
        }
    }
    Spacer(Modifier.height(8.dp))
    Hint(stringResource(R.string.zy_review_hint), z)
}

/** Back, what keeps Next off, and Next: the review's Next says what it does, in warning's color when it erases */
@Composable
private fun Bottom(s: UiState, pages: Pages, z: ZyColors, act: Actions) {
    val stop = pages.blocker(s)
    val f = pages.flow(s)
    val review = s.step == Step.REVIEW
    Column {
        Box(Modifier.fillMaxWidth().height(Design.FRAME.dp).background(z.edge))
        Row(
            Modifier.padding(start = PAD, end = PAD, top = 12.dp, bottom = 16.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            val first = f.indexOf(s.step) <= 0
            Box(Modifier.then(if (first) Modifier.size(0.dp) else Modifier)) {
                if (!first) PageButton(z, stringResource(R.string.zy_back)) { act.back() }
            }
            Text(
                stop?.first?.let { words(it.text) } ?: "",
                color = if (stop?.first?.warn == true) z.warning else z.textSoft,
                fontFamily = Lexend, fontSize = Design.TYPE_META.sp, modifier = Modifier.weight(1f),
            )
            PageButton(
                z,
                stringResource(
                    when {
                        !review -> R.string.zy_next
                        s.action == Action.FRESH -> R.string.zy_erase_install
                        else -> R.string.zy_update_card
                    }
                ),
                go = true, erases = review && s.action == Action.FRESH, enabled = stop == null,
            ) { act.next() }
        }
    }
}

// ---- the write -------------------------------------------------------------------------------

/** One of the write's steps, as the working screen lists them */
enum class WriteStep(val label: Int) { GET(R.string.zy_step_get), CHECK_FILE(R.string.zy_step_check), WRITE(R.string.zy_step_write), READ_BACK(R.string.zy_step_read_back) }

/** The working screen's words and where the write is: here while the image is made ready, and on the writer's screen after */
data class WorkingView(
    val title: Words,
    val sub: Words,
    val steps: List<WriteStep>,
    val now: WriteStep,
    /** 0 to 1, or null while it can't say (a busy bar) */
    val part: Float?,
    val phase: Words,
    val detail: Words?,
    val canStop: Boolean = true,
    val stopping: Boolean = false,
)

fun titleOf(plan: Plan): Words = Res(if (plan.action == Action.FRESH) R.string.zy_working_install else R.string.zy_working_update)

fun subOf(plan: Plan): Words = Res(R.string.zy_working_card, plan.cardName, size(plan.cardSize), plan.deviceName)

fun stepsOf(plan: Plan): List<WriteStep> =
    listOf(if (plan.local) WriteStep.CHECK_FILE else WriteStep.GET, WriteStep.WRITE, WriteStep.READ_BACK)

/** "Downloading · 120 of 352 MB" */
fun bytesPhase(verb: Words, done: Long, total: Long): Words =
    if (total > 0) Res(R.string.zy_phase_bytes, verb, megabytes(done), megabytes(total)) else verb

/** While the image is made ready, here: its stage, in the desktop's words for each */
fun workingOf(plan: Plan, stage: Stage?, done: Long, total: Long, stopping: Boolean): WorkingView {
    val (verb, detail) = when (stage) {
        null -> Res(R.string.zy_phase_starting) to null
        Stage.DOWNLOAD -> Res(R.string.zy_phase_downloading) to Res(R.string.zy_detail_downloading)
        Stage.CHECK -> Res(R.string.zy_phase_checking) to Res(R.string.zy_detail_checking)
        Stage.READ -> Res(R.string.zy_phase_reading) to
            (if (plan.closed) Res(R.string.zy_detail_reading_closed) else Res(R.string.zy_detail_reading, plan.deviceName))
        Stage.CLOSED -> Res(R.string.zy_phase_fetching) to Res(R.string.zy_detail_fetching)
        Stage.UNPACK -> Res(R.string.zy_phase_unpacking) to Res(R.string.zy_detail_unpacking)
    }
    val bytes = stage == Stage.DOWNLOAD || stage == Stage.CHECK || stage == Stage.UNPACK
    return WorkingView(
        titleOf(plan), subOf(plan), stepsOf(plan), stepsOf(plan)[0],
        if (total > 0) (done.toFloat() / total).coerceIn(0f, 1f) else null,
        if (stopping) Res(R.string.zy_phase_stopping) else if (bytes) bytesPhase(verb, done, total) else verb,
        detail, canStop = !stopping, stopping = stopping,
    )
}

/** The write, and its steps: done ones ticked in the accent, the one now ringed */
@Composable
fun Working(z: ZyColors, v: WorkingView, act: Actions, extra: @Composable () -> Unit = {}) {
    Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
    Column(
        Modifier
            .fillMaxWidth()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = PAD, vertical = 24.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Text(
            words(v.title), color = z.text, fontFamily = Lexend, fontWeight = FontWeight.SemiBold, fontSize = Design.TYPE_TITLE.sp,
            textAlign = TextAlign.Center, lineHeight = titleLine(),
        )
        Text(
            words(v.sub), color = z.textDim, fontFamily = Lexend, fontSize = Design.TYPE_META.sp, textAlign = TextAlign.Center,
            modifier = Modifier.padding(top = 4.dp, bottom = 28.dp),
        )
        Row(horizontalArrangement = Arrangement.spacedBy(20.dp), modifier = Modifier.padding(bottom = 22.dp)) {
            val at = v.steps.indexOf(v.now)
            v.steps.forEachIndexed { i, st ->
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    val done = i < at
                    val now = i == at
                    Box(
                        Modifier
                            .size(20.dp)
                            .clip(RoundedCornerShape(50))
                            .background(quickColor(if (done) z.accent else Color.Transparent, "fill"))
                            .border(
                                BorderStroke(
                                    if (now) 2.dp else Design.FRAME.dp,
                                    quickColor(if (done) Color.Transparent else if (now) z.accentInk else z.edge, "frame"),
                                ),
                                RoundedCornerShape(50),
                            ),
                        contentAlignment = Alignment.Center,
                    ) { if (done) Glyph(Glyphs.TICK, z.onAccent, 11.dp, width = 3f) }
                    Text(
                        stringResource(st.label), fontFamily = Lexend, fontSize = Design.TYPE_META.sp,
                        color = quickColor(if (now) z.text else if (done) z.textSoft else z.textDim, "label"),
                    )
                }
            }
        }
        Bar(z, v.part)
        Text(
            words(v.phase), color = z.text, fontFamily = Lexend, fontSize = Design.TYPE_MENU.sp, textAlign = TextAlign.Center,
            modifier = Modifier.padding(top = 14.dp, bottom = 2.dp),
        )
        Text(
            v.detail?.let { words(it) } ?: "", color = z.textDim, fontFamily = Lexend, fontSize = Design.TYPE_META.sp,
            textAlign = TextAlign.Center, modifier = Modifier.widthIn(max = 480.dp).padding(bottom = 26.dp),
        )
        PageButton(z, stringResource(R.string.zy_stop), enabled = v.canStop) { act.stop() }
        extra()
    }
    }
}

/**
 * DESIGN.md 11.2's bar: track, and accent-ink as a mark that follows the part done in quick,
 * linear, as the page's; a third of it going to and fro while it can't say how far (the page's
 * busy: 1.1 s each way, ease-in-out)
 */
@Composable
private fun Bar(z: ZyColors, part: Float?) {
    val shown by animateFloatAsState(part ?: 0.3f, tween(Design.T_QUICK, easing = LinearEasing), label = "part")
    val busy = if (part == null) {
        val to by rememberInfiniteTransition(label = "busy").animateFloat(
            -0.3f, 2.6f, infiniteRepeatable(tween(1100, easing = CubicBezierEasing(0.42f, 0f, 0.58f, 1f)), RepeatMode.Reverse),
            label = "busy",
        )
        to
    } else {
        0f
    }
    Box(
        Modifier
            .widthIn(max = 460.dp)
            .fillMaxWidth()
            .height(6.dp)
            .clip(RoundedCornerShape(3.dp))
            .background(z.track)
    ) {
        Box(
            Modifier
                .fillMaxWidth(if (part == null) 0.3f else shown)
                .height(6.dp)
                .graphicsLayer { translationX = busy * size.width }
                .clip(RoundedCornerShape(3.dp))
                .background(z.accentInk)
        )
    }
}

// ---- how it ended ----------------------------------------------------------------------------

/** The finished screen's words: its title, its head line (in warning's color when it failed), what to do now */
data class FinishedView(val ok: Boolean, val title: Words, val head: Words, val bad: Boolean, val what: Words)

fun finishedOf(f: Finished): FinishedView {
    val plan = f.plan
    val fresh = plan?.action == Action.FRESH
    return when {
        f.ok && plan != null -> {
            val parts = mutableListOf<Words>(
                Res(if (fresh) R.string.zy_finished_fresh_what else R.string.zy_finished_update_what, plan.deviceName)
            )
            if (plan.board != null) parts += Res(R.string.zy_finished_board)
            if (plan.panel != null) parts += Res(R.string.zy_finished_panel)
            FinishedView(
                true, Res(if (fresh) R.string.zy_finished_fresh else R.string.zy_finished_update),
                Res(R.string.zy_finished_held), false, Sentences(parts),
            )
        }
        f.cancelled && !f.wrote -> FinishedView(false, Res(R.string.zy_stopped), Res(R.string.zy_stopped_nothing), false, Res(R.string.zy_stopped_nothing_what))
        f.cancelled -> FinishedView(
            false, Res(R.string.zy_stopped_partway),
            Res(if (fresh) R.string.zy_stopped_fresh else R.string.zy_stopped_update), false,
            Res(if (fresh) R.string.zy_stopped_fresh_what else R.string.zy_stopped_update_what),
        )
        else -> FinishedView(
            false, Res(R.string.zy_failed), f.message ?: Res(R.string.zy_failed_unknown), true,
            Res(if (f.wrote) R.string.zy_failed_wrote else R.string.zy_failed_nothing),
        )
    }
}

@Composable
fun FinishedScreen(z: ZyColors, f: Finished, act: Actions) = FinishedPage(z, finishedOf(f), act)

/**
 * Where Zyper is at [t] of a hop, as the page's @keyframes hop has it: up a 4 dp cell at a time
 * (cells of 4 at 120 dp), 16 dp at the top, and down again, each step held until the next
 */
private fun hopRise(t: Float): androidx.compose.ui.unit.Dp {
    val steps = floatArrayOf(0.029f, 0.088f, 0.155f, 0.244f, 0.476f, 0.565f, 0.632f, 0.691f)
    val up = intArrayOf(4, 8, 12, 16, 12, 8, 4, 0)
    var y = 0
    for (i in steps.indices) if (t >= steps[i]) y = up[i]
    return (-y).dp
}

/** Zyper for the moment that matters, or looking the other way when it failed */
@Composable
fun FinishedPage(z: ZyColors, v: FinishedView, act: Actions) {
    val context = LocalContext.current
    val zyper = remember(v.ok) { runCatching { Zyper.load(context, if (v.ok) "zyper" else "zyper-wrong") }.getOrNull() }
    val land = remember(v.ok) { if (v.ok) runCatching { Zyper.load(context, "zyper-land") }.getOrNull() else null }
    // He hops in twice when it worked, as on the page (.zyper.hop): zyper-hop each, a whole hop
    // a step at a time
    val hop = remember(v) { Animatable(if (v.ok) 0f else 2f) }
    LaunchedEffect(v) { if (v.ok) hop.animateTo(2f, tween(2 * Design.T_ZYPER_HOP, easing = LinearEasing)) }
    Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
    Column(
        Modifier
            .fillMaxWidth()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = PAD, vertical = 24.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        val t = if (hop.value >= 2f) 1f else hop.value % 1f
        val still = if (land != null && t >= 0.743f && t < 0.978f) land else zyper
        still?.Draw(120.dp, Modifier.padding(bottom = 14.dp).offset(y = hopRise(t)))
        Text(
            words(v.title), color = z.text, fontFamily = Lexend, fontWeight = FontWeight.SemiBold, fontSize = Design.TYPE_TITLE.sp,
            textAlign = TextAlign.Center, lineHeight = titleLine(),
        )
        Text(
            words(v.head), color = if (v.bad) z.warning else z.textSoft, fontFamily = Lexend, fontSize = Design.TYPE_MENU.sp,
            textAlign = TextAlign.Center, modifier = Modifier.widthIn(max = 480.dp).padding(top = 4.dp, bottom = 6.dp),
        )
        Text(
            words(v.what), color = z.textDim, fontFamily = Lexend, fontSize = Design.TYPE_META.sp, textAlign = TextAlign.Center,
            modifier = Modifier.widthIn(max = 480.dp).padding(bottom = 26.dp),
        )
        PageButton(z, stringResource(if (v.ok) R.string.zy_done else R.string.zy_back), go = true) { act.finished(v.ok) }
    }
    }
}
