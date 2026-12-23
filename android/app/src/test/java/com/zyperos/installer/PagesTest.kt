package com.zyperos.installer

import com.zyperos.installer.core.InstallerData
import com.zyperos.installer.core.R36sBoot
import eu.depau.etchdroid.R
import com.zyperos.installer.ui.finishedOf
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/**
 * The pages' rules, as the desktop installer's app.js has them: which step shows when, what
 * keeps Next off, the defaults, and what a card's row says
 */
class PagesTest {
    private val data: InstallerData = run {
        var d: File? = File(System.getProperty("user.dir")!!).absoluteFile
        while (d != null && !File(d, "config/handhelds").isFile) d = d.parentFile
        InstallerData.parse(File(d, "android/app/src/main/assets/installer-data.json").readText())
    }
    private val pages = Pages(data)

    private fun reader(key: String = "r1", card: CardInfo? = null, allowed: Boolean = card != null) =
        Reader(key = key, name = "USB3.0 CRW-SD", allowed = allowed, card = card)

    private val pixel2Card = CardInfo(31_914_983_424, device = "pixel2", started = true, label = "ZYPEROS")
    private val blank = CardInfo(15_931_539_456, label = "NO NAME")

    /** The player on [step], with [device] chosen and the reader [r] chosen */
    private fun at(step: Step, device: String = "pixel2", r: Reader = reader(card = pixel2Card)): UiState {
        val s = pages.setDevice(UiState(), device)
        return pages.cardChanged(pages.readersChanged(s, listOf(r))).copy(step = step, reached = step.ordinal)
    }

    @Test
    fun theStepsInTheDesktopsOrderEachWhenItApplies() {
        val update = at(Step.ACTION)
        assertEquals(listOf(Step.DEVICE, Step.CARD, Step.ACTION, Step.SOURCE, Step.EXTRAS, Step.REVIEW), pages.flow(update))
        // An erase sets the home's systems up; the R36S's board is picked
        val fresh = at(Step.ACTION, "r36s", reader(card = blank)).copy(action = Action.FRESH)
        assertEquals(
            listOf(Step.DEVICE, Step.CARD, Step.ACTION, Step.BOARD, Step.SOURCE, Step.EXTRAS, Step.SYSTEMS, Step.REVIEW),
            pages.flow(fresh),
        )
    }

    @Test
    fun updateIsTheDefaultWhereTheCardCanTakeIt() {
        assertEquals(Action.UPDATE, at(Step.CARD).action)
        // No ZyperOS on it: nothing until the player chooses; never Erase by itself
        val none = at(Step.CARD, r = reader(card = blank))
        assertNull(none.action)
        assertEquals(Res(R.string.zy_update_none), pages.updateBlocked(none, pages.selected(none)))
        // A card for another handheld says which
        val other = at(Step.CARD, "r36s")
        assertNull(other.action)
        assertEquals(Res(R.string.zy_card_other, "GKD Pixel 2"), pages.updateBlocked(other, pages.selected(other)))
        // The Brick Pro's card is the Brick's system
        val brick = CardInfo(63_864_569_856, device = "brick", label = "ZYPEROS")
        assertEquals(Action.UPDATE, at(Step.CARD, "brickpro", reader(card = brick)).action)
    }

    @Test
    fun anActionTheCardCanNoLongerTakeIsChosenAgain() {
        val s = at(Step.ACTION)
        assertEquals(Action.UPDATE, s.action)
        val swapped = pages.settle(s.copy(readers = listOf(reader(card = blank))))
        assertNull(swapped.action)
    }

    @Test
    fun readingTheSelectedCardAgainKeepsTheActionChosenForReview() {
        val initial = at(Step.REVIEW, "r36s", reader(card = r36sCard)).copy(action = Action.FRESH)
        val selected = pages.selected(initial)!!
        val reading = initial.copy(readers = listOf(selected.copy(reading = true)))
        val reread = pages.readersChanged(reading, listOf(selected.copy(card = r36sCard.copy())))
        assertEquals(Action.FRESH, pages.plan(reread)!!.action)
        assertEquals(Note(Res(R.string.zy_card_reading_note)), pages.problem(reading, Step.CARD))
        assertEquals(Note(Res(R.string.zy_need_tick)), pages.problem(reread, Step.REVIEW))

        val ticked = reread.copy(eraseFor = pages.eraseKey(selected))
        val thatReaderWithAnotherCard = selected.copy(card = r36sCard.copy(label = "OTHER"))
        val swapped = pages.readersChanged(ticked, listOf(thatReaderWithAnotherCard))
        assertEquals(Action.UPDATE, swapped.action)
        assertNull(swapped.eraseFor)
    }

    @Test
    fun theOnlyReaderIsChosenUpToTheCardStep() {
        val s = pages.setDevice(UiState(), "pixel2")
        assertEquals("r1", pages.readersChanged(s, listOf(reader())).cardKey)
        assertNull(pages.readersChanged(s, listOf(reader("a"), reader("b"))).cardKey)
        // One the app keeps since its last write is not
        assertNull(pages.readersChanged(s, listOf(reader().copy(held = true))).cardKey)
        // Past the Card step the one chosen stays chosen while it is unplugged
        val past = at(Step.SOURCE)
        val out = pages.readersChanged(past, emptyList())
        assertEquals("r1", out.cardKey)
        assertEquals(Note(Res(R.string.zy_card_gone), true), pages.problem(out, Step.CARD))
        val stop = pages.blocker(out)!!
        assertEquals(Step.CARD, stop.second)
        assertTrue(stop.first.warn)
    }

    @Test
    fun aReaderThatDropsAndComesBackKeepsEveryChoice() {
        // Each step past the card's, each action, a card with ZyperOS and one without
        for (step in listOf(Step.ACTION, Step.BOARD, Step.SOURCE, Step.EXTRAS, Step.SYSTEMS, Step.REVIEW)) for (card in listOf(blank, r36sCard)) {
            val was = at(step, "r36s", reader(card = card)).copy(action = Action.FRESH, board = NOT_SURE)
            val ticked = was.copy(eraseFor = pages.eraseKey(pages.selected(was)))
            val gone = pages.readersChanged(ticked, emptyList())
            assertEquals(Note(Res(R.string.zy_card_gone), true), pages.problem(gone, Step.CARD))
            // Back under a new key: Android has to be asked again, then the card read again
            val back = pages.settle(pages.readersChanged(gone, listOf(reader("r2", allowed = false))))
            assertEquals("r2", back.cardKey)
            assertEquals(Note(Res(R.string.zy_card_asking)), pages.problem(back, Step.CARD))
            val read = pages.settle(pages.readersChanged(back, listOf(reader("r2", card = card.copy()))))
            assertNull(pages.problem(read, Step.CARD))
            assertEquals(Action.FRESH, read.action)
            assertEquals(NOT_SURE, read.board)
            assertEquals(step, read.step)
            assertNull(read.lost)
            // The erase is asked about again: the card could have been changed
            assertNull(read.eraseFor)
        }
        // Gone and back between two looks at the list, or back under the same key
        val erase = at(Step.REVIEW, r = reader(card = pixel2Card)).copy(action = Action.FRESH)
        val quick = pages.readersChanged(erase, listOf(reader("r2", allowed = false)))
        assertEquals("r2", quick.cardKey)
        assertEquals(Action.FRESH, pages.readersChanged(quick, listOf(reader("r2", card = pixel2Card))).action)
        val same = pages.readersChanged(pages.readersChanged(erase, emptyList()), listOf(reader("r1", allowed = false)))
        assertEquals(Action.FRESH, pages.readersChanged(same, listOf(reader("r1", card = pixel2Card))).action)
    }

    @Test
    fun aReadThatFailsAsTheReaderDropsKeepsEveryChoice() {
        val erase = at(Step.REVIEW, r = reader(card = blank)).copy(action = Action.FRESH)
        val failed = pages.settle(pages.readersChanged(erase, listOf(reader(allowed = true).copy(error = Raw("I/O error")))))
        assertEquals(Note(Raw("I/O error"), true), pages.problem(failed, Step.CARD))
        assertEquals(Action.FRESH, failed.action)
        // Read well at the next try, in place or after it went away and came back
        assertEquals(Action.FRESH, pages.readersChanged(failed, listOf(reader(card = blank))).action)
        val back = pages.readersChanged(pages.readersChanged(failed, emptyList()), listOf(reader("r2", allowed = false)))
        assertEquals(Action.FRESH, pages.readersChanged(back, listOf(reader("r2", card = blank))).action)
        assertEquals(Action.UPDATE, pages.readersChanged(back, listOf(reader("r2", card = pixel2Card))).action)
    }

    @Test
    fun anotherCardOrAnotherReaderIsNotTheOneThatDropped() {
        val erase = at(Step.REVIEW, r = reader(card = blank)).copy(action = Action.FRESH)
        val gone = pages.readersChanged(erase, emptyList())
        // Another card in it: what to do is chosen again
        val back = pages.readersChanged(gone, listOf(reader("r2", allowed = false)))
        assertEquals(Action.UPDATE, pages.readersChanged(back, listOf(reader("r2", card = pixel2Card))).action)
        assertNull(pages.readersChanged(back, listOf(reader("r2", card = blank.copy(size = 63_864_569_856)))).action)
        // Another reader, or two of the same at once: never chosen by itself
        assertEquals("r1", pages.readersChanged(gone, listOf(reader("r2").copy(id = "other"))).cardKey)
        assertEquals("r1", pages.readersChanged(gone, listOf(reader("r2"), reader("r3"))).cardKey)
        // One of the same model that was there all along is not the one that dropped
        val two = at(Step.REVIEW).copy(readers = listOf(reader(card = pixel2Card), reader("r9", allowed = false)))
        assertEquals("r1", pages.readersChanged(two, listOf(reader("r9", allowed = false))).cardKey)
    }

    @Test
    fun aWriteStartsOnlyForTheReaderItWasMadeReadyFor() {
        val rel = ReleaseInfo("1.1.2", setOf("pixel2"), Release("v1.1.2", emptyList()))
        val s = at(Step.REVIEW).copy(action = Action.FRESH, release = rel).let { it.copy(eraseFor = pages.eraseKey(pages.selected(it))) }
        val working = s.copy(screen = Screen.WORKING, work = Work(pages.plan(s)!!, s.cardKey))
        assertTrue(pages.ready(working))
        assertFalse(pages.ready(s))
        val gone = pages.readersChanged(working, emptyList())
        assertFalse(pages.ready(gone))
        val back = pages.readersChanged(pages.readersChanged(gone, listOf(reader("r2", allowed = false))), listOf(reader("r2", card = pixel2Card)))
        assertFalse(pages.ready(back))
        // An update has no box to tick: the reader alone tells
        assertFalse(pages.ready(back.copy(action = Action.UPDATE)))
        assertTrue(pages.ready(working.copy(action = Action.UPDATE)))
    }

    @Test
    fun nextWaitsForTheStepAndEveryOneBeforeIt() {
        val s = pages.setDevice(UiState(), "pixel2").copy(step = Step.CARD)
        assertEquals(Note(Res(R.string.zy_need_reader)), pages.problem(s, Step.CARD))
        assertEquals(Step.CARD, pages.next(s).step)
        // A reader not allowed yet, then not read yet
        val r = pages.readersChanged(s, listOf(reader(allowed = false)))
        assertEquals(Note(Res(R.string.zy_card_asking)), pages.problem(r, Step.CARD))
        val denied = r.copy(readers = listOf(reader(allowed = false).copy(asked = true)))
        assertTrue(pages.problem(denied, Step.CARD)!!.warn)
        val read = at(Step.CARD)
        assertEquals(Step.ACTION, pages.next(read).step)
        assertEquals(Step.CARD, pages.back(pages.next(read)).step)
    }

    @Test
    fun theSourceStepSaysWhatIsMissing() {
        val s = at(Step.SOURCE)
        assertEquals(Note(Res(R.string.zy_looking)), pages.problem(s, Step.SOURCE))
        val rel = ReleaseInfo("1.1.1", setOf("brick"), Release("v1.1.1", emptyList()))
        assertTrue(pages.problem(s.copy(release = rel), Step.SOURCE)!!.warn)
        assertNull(pages.problem(s.copy(release = rel.copy(devices = setOf("pixel2"))), Step.SOURCE))
        // An image file for another handheld
        val img = ImageInfo("ZyperOS-v1.1.1-r36s.img", "r36s", 1_090_519_040, SourceRef.Plain("content://x", 1))
        val file = s.copy(source = Source.FILE, image = img)
        assertEquals(Res(R.string.zy_image_other, img.name, "R36S", "GKD Pixel 2"), pages.problem(file, Step.SOURCE)!!.text)
        // The Brick's image is the Brick Pro's
        val brickImg = img.copy(device = "brick")
        assertTrue(pages.imageFor(brickImg, "brickpro"))
        assertFalse(pages.imageFor(brickImg, "smartpro"))
    }

    @Test
    fun anEraseNeedsItsBoxTickedForThisCard() {
        val s = at(Step.REVIEW).copy(action = Action.FRESH)
        assertEquals(Note(Res(R.string.zy_need_tick)), pages.problem(s, Step.REVIEW))
        val ticked = s.copy(eraseFor = pages.eraseKey(pages.selected(s)))
        assertNull(pages.problem(ticked, Step.REVIEW))
        // Another card in the reader: ticked again
        val other = ticked.copy(readers = listOf(reader(card = pixel2Card.copy(size = 63_864_569_856))))
        assertEquals(Note(Res(R.string.zy_need_tick)), pages.problem(other, Step.REVIEW))
        // An update has no box
        assertNull(pages.problem(at(Step.REVIEW), Step.REVIEW))
    }

    @Test
    fun theHomesSystemsAndThePlan() {
        val s = at(Step.SYSTEMS).copy(action = Action.FRESH)
        val all = pages.systemsFor("pixel2")
        assertTrue(all.any { it.tag == "PRT" })
        val none = s.copy(systemsOff = all.map { it.tag }.toSet())
        assertEquals(Note(Res(R.string.zy_need_system)), pages.problem(none, Step.SYSTEMS))
        val some = s.copy(systemsOff = setOf("N64", "PSP"))
        assertEquals(listOf("N64", "PSP"), pages.plan(some)!!.systemsOff)
        // Only an erase writes them
        assertEquals(emptyList<String>(), pages.plan(some.copy(action = Action.UPDATE))!!.systemsOff)
        // The R36S's Not sure writes no board
        val r36s = at(Step.BOARD, "r36s", reader(card = blank)).copy(action = Action.FRESH)
        assertNull(pages.plan(r36s)!!.board)
        assertEquals("v21", pages.plan(r36s.copy(board = "v21"))!!.board!!.id)
    }

    @Test
    fun aMotorItsOwnerAddedGoesBesideAGenuineBoardOnly() {
        val r36s = at(Step.BOARD, "r36s", reader(card = blank)).copy(action = Action.FRESH)
        // Off until it is ticked: the plan writes the board alone
        assertFalse(pages.plan(r36s.copy(board = "v21"))!!.motor)
        assertNull(pages.plan(r36s.copy(board = "v21"))!!.writes!!.parts)
        // Ticked beside a genuine board: its lines and the motor's
        val v21 = pages.plan(r36s.copy(board = "v21", motor = true))!!
        assertTrue(v21.motor)
        assertEquals("v21", v21.writes!!.id)
        assertEquals(data.r36s.motor, v21.writes!!.parts)
        // Beside Not sure: the motor's line alone, the card keeps its own panel
        val notSure = pages.plan(r36s.copy(motor = true))!!
        assertNull(notSure.board)
        assertNull(notSure.writes!!.value())
        assertEquals(data.r36s.motor, notSure.writes!!.parts)
        // Never beside a board with parts or a handheld of its own, or a clone board
        for (b in listOf("rgb20s", "hl-r36h-v21", "r36xx-v21", "v2p1")) {
            assertFalse(b, pages.motorFits(data.r36s.board(b)))
            val p = pages.plan(r36s.copy(board = b, motor = true))!!
            assertFalse(b, p.motor)
            assertEquals(b, data.r36s.board(b).parts, p.writes!!.parts)
        }
        // And not for a handheld whose board isn't picked
        assertFalse(pages.plan(at(Step.SOURCE).copy(motor = true))!!.motor)
    }

    @Test
    fun aCardsRowSaysWhatIsOnIt() {
        val fresh = reader(card = CardInfo(31_914_983_424, device = "r36s", started = false))
        assertEquals(Res(R.string.zy_card_new, "R36S"), pages.cardName(fresh))
        assertEquals(
            Joined(listOf(Res(R.string.zy_card_zyperos, "R36S"), Res(R.string.zy_card_not_started), Raw("USB3.0 CRW-SD"))),
            pages.describe(fresh).first,
        )
        assertEquals(Raw("ZYPEROS"), pages.cardName(reader(card = pixel2Card)))
        // A large disk is said to be one, in warning's color
        assertTrue(pages.describe(reader(card = blank.copy(size = 512_000_000_000))).second)
        // A handheld's Flash Drive is shown, never chosen
        val drive = reader(card = CardInfo(0, flashDrive = true))
        assertFalse(pages.choosable(drive))
        assertEquals(Res(R.string.zy_flash_drive) to true, pages.describe(drive))
    }

    @Test
    fun theBoardStepAlsoAppliesToAHandheldWithScreenPanels() {
        val flow = listOf(Step.DEVICE, Step.CARD, Step.ACTION, Step.BOARD, Step.SOURCE, Step.EXTRAS, Step.REVIEW)
        for (id in listOf("g350", "rg35xxsp")) {
            val s = at(Step.ACTION, id, reader(card = blank)).copy(action = Action.UPDATE)
            assertEquals(id, flow, pages.flow(s))
            // No boards, no motor: only the handheld's panels
            assertTrue(pages.boards(s).isEmpty())
            assertEquals(data.panels(id)!!.rows, pages.panelRows(s))
        }
        assertFalse(pages.applies(at(Step.ACTION), Step.BOARD))
        assertTrue(pages.panelRows(at(Step.ACTION)).isEmpty())
        assertNull(pages.panelFor(at(Step.ACTION)))
        // The R36S's board step is as it was
        val r36s = at(Step.ACTION, "r36s", reader(card = blank))
        assertTrue(pages.applies(r36s, Step.BOARD))
        assertTrue(pages.panelRows(r36s).isEmpty())
        assertNull(pages.plan(r36s.copy(action = Action.FRESH, step = Step.REVIEW))!!.panel)
    }

    @Test
    fun theFirstPanelIsTheDefaultAndAPickedOneGoesInThePlan() {
        val s = at(Step.BOARD, "g350", reader(card = blank)).copy(action = Action.FRESH)
        val rows = data.panels("g350")!!.rows
        assertEquals(rows[0], pages.panelFor(s))
        assertNull(pages.plan(s)!!.panel!!.panel)
        val picked = s.copy(panel = rows[1].id)
        assertEquals(rows[1], pages.panelFor(picked))
        assertEquals(rows[1], pages.plan(picked)!!.panel)
        // A pick left from another handheld is no pick here
        assertEquals(rows[0], pages.panelFor(s.copy(panel = "rg35xxsp-v2")))
    }

    @Test
    fun anUpdateStartsOnThePanelTheCardsOwnFilePicks() {
        val rows = data.panels("g350")!!.rows
        val card = CardInfo(15_931_539_456, device = "g350", label = "ZYPEROS", panel = rows[1].id)
        val update = at(Step.BOARD, "g350", reader(card = card))
        assertEquals(Action.UPDATE, update.action)
        assertEquals(rows[1], pages.panelFor(update))
        // The player's own pick, the first row included, stands
        assertEquals(rows[0], pages.panelFor(update.copy(panel = rows[0].id)))
        // An erase starts on the card's own default
        assertEquals(rows[0], pages.panelFor(update.copy(action = Action.FRESH)))
    }

    @Test
    fun theFinishedScreenSaysWhatToDoIfThePanelStaysBlack() {
        val s = at(Step.REVIEW, "rg35xxsp", reader(card = blank)).copy(action = Action.FRESH)
        val plan = pages.plan(s)!!
        assertEquals("Plus panel", plan.panel!!.name)
        val said = finishedOf(Finished(true, wrote = true, plan = plan)).what
        assertEquals(Sentences(listOf(Res(R.string.zy_finished_fresh_what, plan.deviceName), Res(R.string.zy_finished_panel))), said)
    }

    private val r36sLines = R36sBoot.CardLines("4v22", null, "r36h", null, "blue", "hl-r36h-v21")
    private val r36sCard = CardInfo(15_931_539_456, device = "r36s", label = "ZYPEROS", boardLines = r36sLines)

    @Test
    fun anUpdateKeepsTheBoardTheCardHasUntilOneIsPicked() {
        val s = at(Step.BOARD, "r36s", reader(card = r36sCard))
        assertEquals(Action.UPDATE, s.action)
        assertTrue(pages.keepsBoard(s))
        // The card's own board id is the row shown, and its lines go in the image
        assertEquals("hl-r36h-v21", pages.boardFor(s)!!.id)
        val plan = pages.plan(s)!!
        assertTrue(plan.keeps)
        assertEquals(r36sLines, plan.keepLines)
        assertEquals("hl-r36h-v21", plan.keepBoard!!.id)
        assertNull(plan.board)
        assertNull(plan.writes)
        // No motor while kept
        assertFalse(pages.plan(s.copy(motor = true))!!.motor)
        // A card with no board id (or one that is no board's) shows no row
        val noId = s.copy(readers = listOf(reader(card = r36sCard.copy(boardLines = r36sLines.let { R36sBoot.CardLines("4v22", null, null, null, null, "future") }))))
        assertNull(pages.boardFor(noId))
        assertTrue(pages.plan(noId)!!.keeps)
        // A card whose lines could not be read, or has none: kept, nothing to write
        val unread = s.copy(readers = listOf(reader(card = r36sCard.copy(boardLines = null))))
        assertTrue(pages.keepsBoard(unread))
        assertNull(pages.boardFor(unread))
        assertNull(pages.plan(unread)!!.keepLines)
    }

    @Test
    fun aPickedBoardNotSureIncludedIsNotKeptAndAnEraseNeverKeeps() {
        val s = at(Step.BOARD, "r36s", reader(card = r36sCard))
        val notSure = s.copy(board = NOT_SURE)
        assertFalse(pages.keepsBoard(notSure))
        assertEquals(NOT_SURE, pages.boardFor(notSure)!!.id)
        val p = pages.plan(notSure)!!
        assertFalse(p.keeps)
        assertNull(p.keepLines)
        assertNull(p.keepBoard)
        // A board picked is written as before, and takes a motor
        val v21 = pages.plan(s.copy(board = "v21", motor = true))!!
        assertFalse(v21.keeps)
        assertEquals("v21", v21.board!!.id)
        assertTrue(v21.motor)
        // An erase starts on Not sure and keeps nothing
        val erase = s.copy(action = Action.FRESH)
        assertFalse(pages.keepsBoard(erase))
        assertEquals(NOT_SURE, pages.boardFor(erase)!!.id)
        assertFalse(pages.plan(erase)!!.keeps)
        assertNull(pages.plan(erase)!!.keepLines)
        // And a handheld whose board is not picked keeps nothing
        assertFalse(pages.keepsBoard(at(Step.SOURCE)))
        assertFalse(pages.plan(at(Step.SOURCE))!!.keeps)
    }
}
