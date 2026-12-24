package com.zyperos.installer

import com.zyperos.installer.core.InstallerData
import com.zyperos.installer.core.R36sBoot
import eu.depau.etchdroid.R

/**
 * The desktop installer's steps (installer/ui/app.js's FLOW), one on screen at a time, each one
 * choice, Back and Next under them and the track at the top that says where the player is: the
 * handheld, the card, what to do, the R36S's board, which ZyperOS, the extras, for an erase the
 * systems on the home, and the review, which names the card and its size before anything is
 * written. A step with nothing to ask for the choices made is skipped (applies()); Next waits
 * until the step on screen, and every one before it, is complete (problem()). Then the write and
 * how it ended. Where a phone can't do what the desktop does, the step is there and says so.
 */
enum class Step(val track: Int) {
    DEVICE(R.string.zy_track_device),
    CARD(R.string.zy_track_card),
    ACTION(R.string.zy_track_action),
    BOARD(R.string.zy_track_board),
    SOURCE(R.string.zy_track_source),
    EXTRAS(R.string.zy_track_extras),
    SYSTEMS(R.string.zy_track_systems),
    REVIEW(R.string.zy_track_review),
}

/** What to do with the card: Update card where it can be, Erase and install always */
enum class Action { UPDATE, FRESH }

/** Which ZyperOS: the latest release, or an image file on the phone */
enum class Source { RELEASE, FILE }

/** The main screen (the steps), the write and how it ended */
enum class Screen { MAIN, WORKING, FINISHED }

/**
 * What the card in a reader has, once it is read: its size, the handheld whose system is on it
 * (the one with that image: the Brick's for a Brick Pro's card), whether its first start has
 * made its games partition, and the name that partition (or its largest) gives it
 */
data class CardInfo(
    val size: Long,
    /** The handheld whose system is on it, or the one its own file names (CardProbe.carriedOf: a Brick Pro's card) */
    val device: String? = null,
    val started: Boolean = true,
    val label: String? = null,
    /** A ZyperOS handheld's Flash Drive: only the ZYPEROS part of its card. Shown, never chosen */
    val flashDrive: Boolean = false,
    /** The screen panel row (its id) the card's own boot file picks, for a handheld with panels; null for none */
    val panel: String? = null,
    /** The R36S's board lines the card's own r36s-boot.txt gives, for a handheld with boards; null for none or none readable */
    val boardLines: R36sBoot.CardLines? = null,
)

/**
 * A USB card reader plugged into the phone: the desktop's card. Android lets the app read it once
 * the player says so ([allowed]); until then only the reader's name is known.
 */
data class Reader(
    /** The USB device's name, which stays the same while it is plugged in: a new one each time it connects */
    val key: String,
    /** The reader's own name */
    val name: String,
    /** What the reader says it is, the same each time it connects (ZyperViewModel.identity) */
    val id: String = name,
    val allowed: Boolean = false,
    /** Android asked whether the app may use it, since it was plugged in */
    val asked: Boolean = false,
    val reading: Boolean = false,
    val card: CardInfo? = null,
    /** Why its card can't be read (no card in it, a reader that doesn't answer) */
    val error: Words? = null,
    /** The app keeps it since its last write, so the phone leaves the card alone (CardHold) */
    val held: Boolean = false,
)

/**
 * The release this app writes (Releases.mine), as the Source step offers it: its version, and the
 * handhelds it has a card image for
 */
data class ReleaseInfo(val version: String, val devices: Set<String>, val release: Release, val own: Boolean = false)

/** An image file the player chose, once it is checked: its name, the handheld it is for, its size */
data class ImageInfo(val name: String, val device: String, val size: Long, val ref: SourceRef)

data class UiState(
    val screen: Screen = Screen.MAIN,
    val step: Step = Step.DEVICE,
    /** The furthest step seen: the track goes back to any step before it */
    val reached: Int = 0,
    val device: String? = null,
    val deviceByHand: Boolean = false,
    val readers: List<Reader> = emptyList(),
    /** The reader chosen. Past the Card step it stays chosen while it is unplugged */
    val cardKey: String? = null,
    /**
     * The reader chosen, as it was before it went away past the Card step, until its card is read
     * again: some phones drop a reader for a moment, and it comes back under another key
     */
    val lost: Reader? = null,
    /** None until chosen, or Update when the card can take it. Never Erase by itself */
    val action: Action? = null,
    /** The R36S's board picked ("not-sure" is a pick); null until one is: an update then keeps the card's own */
    val board: String? = null,
    /** A rumble motor the owner added (r36s.rs's MOTOR): ticked beside a board that can take one, off until it is */
    val motor: Boolean = false,
    /** The screen panel row picked, by id, for a handheld with panels: null is the first row, or the card's own on an update */
    val panel: String? = null,
    val source: Source = Source.RELEASE,
    val release: ReleaseInfo? = null,
    val releaseError: Words? = null,
    val image: ImageInfo? = null,
    /** The image file being checked: its name */
    val imageChecking: String? = null,
    val imageDone: Long = 0,
    val imageTotal: Long = -1,
    val imageError: Words? = null,
    /** The systems turned off on the Systems step, by tag: none, so every system is on */
    val systemsOff: Set<String> = emptySet(),
    /** The review's box, ticked for this card ("key size"), for an erase */
    val eraseFor: String? = null,
    /** The write while it runs here (the image made ready), and how it ended */
    val work: Work? = null,
    val finished: Finished? = null,
    /** The prepared image to hand to the writer, once */
    val launch: PreparedImage? = null,
)

const val NOT_SURE = "not-sure"

/** A card this big is likely a drive, not a card: said on its row */
const val LARGE = 256_000_000_000L

/** The write, as the working screen shows it: what it is, and where it is */
data class Work(
    val plan: Plan,
    /** The reader it was started for: one that went away and came back is asked about again */
    val key: String? = null,
    val stage: Stage? = null,
    val done: Long = 0,
    val total: Long = -1,
    val stopping: Boolean = false,
)

/** What a write does, from the choices: the review's, the working screen's and the finished screen's words come from it */
data class Plan(
    val cardName: Words,
    val cardSize: Long,
    val device: String,
    val deviceName: String,
    val action: Action,
    /** An image file on the phone, not the release */
    val local: Boolean,
    /** The R36S's board written, or null */
    val board: InstallerData.Board?,
    /** An update that keeps the board the card has (none picked), for a handheld with boards */
    val keeps: Boolean = false,
    /** The card's own board lines, put in the image's file when [keeps]; null for none, nothing written */
    val keepLines: R36sBoot.CardLines? = null,
    /** The board row the card's own zy_board_id names, when [keeps] and it is one */
    val keepBoard: InstallerData.Board? = null,
    /** A rumble motor the owner added, written with the board: its zy_board= line */
    val motor: Boolean,
    /** The board the write takes: [board], with the motor when it goes, or the motor alone on Not sure */
    val writes: InstallerData.Board?,
    /** The screen panel picked (the card's own default is the first row), or null for a handheld with none */
    val panel: InstallerData.Panel? = null,
    val systemsOff: List<String>,
    /** Its images list closed files, which the app fetches first */
    val closed: Boolean,
)

/** How a write ended, as the finished screen says it */
data class Finished(
    val ok: Boolean,
    val cancelled: Boolean = false,
    /** Anything went on the card */
    val wrote: Boolean = false,
    val message: Words? = null,
    val plan: Plan? = null,
)

/** The pages' rules, on the shared data: which step shows, what keeps one from being complete, the defaults */
class Pages(val data: InstallerData) {
    fun handheld(id: String?): InstallerData.Handheld? = id?.let { data.handheld(it) }

    fun deviceName(id: String?): String = handheld(id)?.name ?: ""

    /** The handheld whose image a handheld is written with: its own, or the one that carries it */
    private fun imageOf(id: String): String = handheld(id)?.let { data.imageOf(it).id } ?: id

    /** A card with ZyperOS for [has] is one for handheld [d]: the same, or the one whose image carries [d] */
    fun cardFor(has: String, d: String?): Boolean = d != null && (has == d || has == imageOf(d))

    fun selected(s: UiState): Reader? = s.readers.firstOrNull { it.key == s.cardKey }

    /** A card not started yet has no games partition to name it by */
    fun cardName(r: Reader): Words {
        val c = r.card
        if (c?.device != null && !c.started) return Res(R.string.zy_card_new, deviceName(c.device))
        return Raw(c?.label ?: r.name)
    }

    /** A reader that can be chosen: not kept from the last write, and no handheld's Flash Drive */
    fun choosable(r: Reader): Boolean = !r.held && r.card?.flashDrive != true

    /** One line for a reader's row: what is on its card, and the reader; true when it is a warning */
    fun describe(r: Reader): Pair<Words, Boolean> {
        if (r.held) return Res(R.string.zy_card_held) to true
        val c = r.card
        if (r.error != null) return r.error to true
        if (c == null) {
            return (if (r.reading) Res(R.string.zy_card_reading) else Res(R.string.zy_card_unread)) to false
        }
        if (c.flashDrive) return Res(R.string.zy_flash_drive) to true
        val parts = mutableListOf<Words>()
        if (c.device != null) {
            parts += Res(R.string.zy_card_zyperos, deviceName(c.device))
            if (!c.started) parts += Res(R.string.zy_card_not_started)
        } else {
            parts += Res(R.string.zy_card_no_zyperos)
        }
        // The reader, where the card's name isn't the reader's
        if (cardName(r) != Raw(r.name)) parts += Raw(r.name)
        if (c.size > LARGE) return Res(R.string.zy_card_large, Joined(parts)) to true
        return Joined(parts) to false
    }

    /** Why an update can't be done on this card, or null if it can (or there is no card yet to ask about) */
    fun updateBlocked(s: UiState, r: Reader?): Words? {
        val c = r?.card ?: return null
        if (c.device == null) return Res(R.string.zy_update_none)
        if (!cardFor(c.device, s.device)) return otherDevice(c.device)
        return null
    }

    /** A card with ZyperOS for another handheld than the one chosen */
    private fun otherDevice(d: String) = Res(R.string.zy_card_other, deviceName(d))

    /** What the card can take: Update, where it can be done; else nothing until the player chooses */
    fun defaultAction(s: UiState, r: Reader?): Action? =
        if (r?.card != null && s.device != null && updateBlocked(s, r) == null) Action.UPDATE else null

    /** The boards to pick, for a handheld whose board is picked: the R36S's */
    fun boards(s: UiState): List<InstallerData.Board> =
        if (handheld(s.device)?.boards == true) data.r36s.boards else emptyList()

    /**
     * Whether the board step keeps the board the card has now: an update of a handheld whose board is
     * picked, with none picked yet (Not sure is a pick). An erase never keeps.
     */
    fun keepsBoard(s: UiState): Boolean =
        s.board == null && s.action == Action.UPDATE && handheld(s.device)?.boards == true

    /** The row the card's own zy_board_id names, while its board is kept; null for none or an id that is no board's */
    fun keptRow(s: UiState): InstallerData.Board? {
        if (!keepsBoard(s)) return null
        val id = selected(s)?.card?.boardLines?.boardId ?: return null
        return boards(s).firstOrNull { it.id == id }
    }

    /** The board picked, while a system is written on a handheld whose board is picked; while kept, the card's own row, if it names one */
    fun boardFor(s: UiState): InstallerData.Board? {
        val boards = boards(s)
        if (boards.isEmpty()) return null
        if (keepsBoard(s)) return keptRow(s)
        return boards.firstOrNull { it.id == (s.board ?: NOT_SURE) } ?: boards[0]
    }

    /**
     * Whether a board can take a motor its owner added (r36s.rs's motor_fits): a genuine board on
     * the R36S's own tree with no zy_board= line of its own and no handheld named, Not sure included
     */
    fun motorFits(b: InstallerData.Board?): Boolean = b != null && b.motorFits()

    /** The motor ticked, for the board a write takes */
    fun motorFor(s: UiState): Boolean = s.motor && !keepsBoard(s) && motorFits(boardFor(s))

    /** The R36S's board by its name, with its panel where the name doesn't say it */
    fun boardLabel(b: InstallerData.Board): String =
        if (b.name.contains("panel", ignoreCase = true)) b.name
        else b.name + " · panel " + (b.panel ?: data.r36s.defaultPanel)

    /** The screen panels to pick, for a handheld whose units come with more than one */
    fun panelRows(s: UiState): List<InstallerData.Panel> = data.panels(s.device)?.rows ?: emptyList()

    /**
     * The panel row picked, for a handheld with panels: the one chosen; else, on an update, the one
     * the card's own boot file picks (so a card set to another panel keeps it); else the first, the
     * card's own default
     */
    fun panelFor(s: UiState): InstallerData.Panel? {
        val rows = panelRows(s)
        if (rows.isEmpty()) return null
        val own = if (s.action == Action.UPDATE) selected(s)?.card?.panel else null
        return rows.firstOrNull { it.id == s.panel } ?: rows.firstOrNull { it.id == own } ?: rows[0]
    }

    /** The systems on the Systems step for this handheld: Ports only where ports run */
    fun systemsFor(device: String?): List<InstallerData.HomeSystem> {
        val ports = handheld(device)?.ports == true
        return data.systems.filter { it.tag != "PRT" || ports }
    }

    /** The tags turned off that this handheld has */
    fun systemsOff(s: UiState): List<String> = systemsFor(s.device).map { it.tag }.filter { it in s.systemsOff }

    /** Whether a step has anything to ask, for the choices made so far */
    fun applies(s: UiState, step: Step): Boolean = when (step) {
        Step.BOARD -> boards(s).isNotEmpty() || panelRows(s).isNotEmpty()
        // An erase only: the card's first start sets the home up from it
        Step.SYSTEMS -> s.action == Action.FRESH
        else -> true
    }

    fun flow(s: UiState): List<Step> = Step.entries.filter { applies(s, it) }

    /** The image file is ZyperOS for the handheld chosen: its own image, or the one that carries it */
    fun imageFor(img: ImageInfo, d: String?): Boolean = d != null && img.device == imageOf(d)

    /** What keeps a step from being complete; null when it is */
    fun problem(s: UiState, step: Step): Note? {
        val r = selected(s)
        return when (step) {
            Step.DEVICE -> if (s.device == null) Note(Res(R.string.zy_need_device)) else null
            Step.CARD -> when {
                r == null && s.cardKey != null -> Note(Res(R.string.zy_card_gone), true)
                s.readers.isEmpty() -> Note(Res(R.string.zy_need_reader))
                // A handheld's Flash Drive and no reader that can be chosen: the card itself has
                // to go in a reader
                r == null && s.readers.none { choosable(it) } && s.readers.any { it.card?.flashDrive == true } ->
                    Note(Res(R.string.zy_need_card_reader))
                r == null -> Note(Res(R.string.zy_need_card))
                r.held -> Note(Res(R.string.zy_card_held), true)
                !r.allowed && r.asked -> Note(Res(R.string.zy_card_denied), true)
                !r.allowed -> Note(Res(R.string.zy_card_asking))
                r.error != null -> Note(r.error, true)
                r.reading || r.card == null -> Note(Res(R.string.zy_card_reading_note))
                r.card.flashDrive -> Note(Res(R.string.zy_flash_drive), true)
                else -> null
            }
            Step.ACTION -> if (s.action == null) Note(Res(R.string.zy_need_action)) else null
            Step.BOARD -> null
            Step.SOURCE -> if (s.source == Source.RELEASE) {
                val rel = s.release
                when {
                    rel == null -> if (s.releaseError != null) Note(s.releaseError, true) else Note(Res(R.string.zy_looking))
                    s.device !in rel.devices -> Note(Res(R.string.zy_release_no_image, rel.version, deviceName(s.device)), true)
                    else -> null
                }
            } else {
                val img = s.image
                when {
                    s.imageChecking != null -> Note(Res(R.string.zy_image_checking))
                    s.imageError != null -> Note(Res(R.string.zy_image_another, s.imageError), true)
                    img == null -> Note(Res(R.string.zy_need_image))
                    !imageFor(img, s.device) -> Note(
                        Res(R.string.zy_image_other, img.name, deviceName(img.device), deviceName(s.device)), true
                    )
                    else -> null
                }
            }
            Step.EXTRAS -> null
            // A home with no system on it has nothing to play
            Step.SYSTEMS -> if (systemsOff(s).size == systemsFor(s.device).size) Note(Res(R.string.zy_need_system)) else null
            Step.REVIEW ->
                if (s.action == Action.FRESH && s.eraseFor != eraseKey(r)) Note(Res(R.string.zy_need_tick)) else null
        }
    }

    /** What stops Next on this step: its own problem, or one a step before it has now, named by that step */
    fun blocker(s: UiState): Pair<Note, Step?>? {
        for (step in flow(s)) {
            val p = problem(s, step)
            if (p != null && step != s.step) return Note(Res(R.string.zy_step_problem, Res(step.track), p.text), true) to step
            if (p != null) return p to null
            if (step == s.step) return null
        }
        return null
    }

    fun eraseKey(r: Reader?): String? = r?.card?.let { r.key + " " + it.size }

    /**
     * The state made right for its choices, as the desktop's render() does each time: an action
     * this card can no longer take is chosen again, and a step with nothing to ask now goes to the
     * one before it
     */
    fun settle(s: UiState): UiState {
        var t = s
        val r = selected(t)
        if (t.action == Action.UPDATE && updateBlocked(t, r) != null) t = t.copy(action = null)
        if (t.screen == Screen.MAIN && !applies(t, t.step)) {
            val before = Step.entries.filter { it.ordinal < t.step.ordinal && applies(t, it) }
            t = t.copy(step = before.lastOrNull() ?: Step.DEVICE)
        }
        return t
    }

    /** The handheld, chosen by hand: what to do is chosen again for it */
    fun setDevice(s: UiState, id: String): UiState =
        s.copy(device = id, deviceByHand = true).let { it.copy(action = defaultAction(it, selected(it))) }

    /** A card chosen, or read: its handheld, unless one was chosen by hand; and what to do, again */
    fun cardChanged(s: UiState): UiState {
        val r = selected(s)
        val d = r?.card?.device
        val t = if (d != null && !s.deviceByHand) s.copy(device = d) else s
        return t.copy(action = defaultAction(t, r), eraseFor = null, lost = null)
    }

    /**
     * The readers plugged in now: up to the Card step the only one is chosen; past it, the one
     * chosen stays. When that one goes away and comes back it is chosen again under its new key,
     * and with the same card in it every choice stays, but for the review's box, which is for a
     * card in a reader that was not taken out
     */
    fun readersChanged(s: UiState, readers: List<Reader>): UiState {
        val before = s.cardKey
        var t = s.copy(readers = readers)
        if (readers.none { it.key == t.cardKey }) {
            if (t.step.ordinal <= Step.CARD.ordinal) {
                t = t.copy(cardKey = readers.singleOrNull()?.takeIf { choosable(it) }?.key, lost = null)
            } else {
                val lost = s.lost ?: selected(s)
                // Two of the same model that come at once can't be told apart: the player chooses
                val back = readers.filter { r -> r.id == lost?.id && s.readers.none { it.key == r.key } }.singleOrNull()
                t = t.copy(lost = lost, cardKey = back?.key ?: t.cardKey, eraseFor = null)
            }
        } else if (t.step.ordinal > Step.CARD.ordinal) {
            // A reader about to go away fails its read first
            val was = selected(s)
            val now = selected(t)
            if (was?.card != null && now?.card == null && now?.error != null) t = t.copy(lost = was, eraseFor = null)
        }
        val lost = t.lost
        if (lost != null) {
            val card = selected(t)?.card ?: return t
            return if (card == lost.card) t.copy(lost = null) else cardChanged(t)
        }
        return if (t.cardKey != before || selected(t)?.card != selected(s)?.card) cardChanged(t) else t
    }

    /** Whether the write made ready can start: for the reader it was made for, there all along, with nothing left to ask */
    fun ready(s: UiState): Boolean = s.work != null && s.work.key == s.cardKey && s.lost == null && blocker(s) == null

    fun go(s: UiState, step: Step): UiState =
        s.copy(step = step, reached = maxOf(s.reached, step.ordinal), eraseFor = null)

    fun next(s: UiState): UiState {
        if (blocker(s) != null || s.step == Step.REVIEW) return s
        val f = flow(s)
        val i = f.indexOf(s.step)
        return if (i >= 0 && i + 1 < f.size) go(s, f[i + 1]) else s
    }

    fun back(s: UiState): UiState {
        val f = flow(s)
        val i = f.indexOf(s.step)
        return if (i > 0) go(s, f[i - 1]) else s
    }

    /** What the write does, from the choices */
    fun plan(s: UiState): Plan? {
        val r = selected(s) ?: return null
        val c = r.card ?: return null
        val h = handheld(s.device) ?: return null
        val action = s.action ?: return null
        val keeps = keepsBoard(s)
        val board = if (keeps) null else boardFor(s)
        val motor = motorFor(s)
        return Plan(
            cardName = cardName(r), cardSize = c.size, device = h.id, deviceName = h.name, action = action,
            local = s.source == Source.FILE,
            panel = panelFor(s),
            board = board?.takeIf { it.value() != null },
            keeps = keeps,
            keepLines = if (keeps) c.boardLines else null,
            keepBoard = keptRow(s),
            motor = motor,
            writes = if (motor) board?.withMotor(data.r36s.motor) else board?.takeIf { it.value() != null },
            systemsOff = if (applies(s, Step.SYSTEMS)) systemsOff(s) else emptyList(),
            closed = h.closed,
        )
    }

    /** The track: each step that applies, then the write */
    fun track(s: UiState): List<Step> = flow(s)
}
