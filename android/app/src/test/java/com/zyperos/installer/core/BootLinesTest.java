package com.zyperos.installer.core;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertThrows;

import java.io.File;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import org.junit.Test;

/** The board's lines and the carried handheld's line, into a boot partition and read back, as r36s.rs and carried.rs */
public class BootLinesTest {
    private static String read(BootFat fat, String path) throws Exception {
        byte[] b = fat.read(path);
        return b == null ? null : new String(b, StandardCharsets.UTF_8);
    }

    /** An R36S's boot partition: its r36s-boot.txt and the overlays it has */
    private static File r36s(String... overlays) throws Exception {
        File img = BootFatTest.imageHead(BootFatTest.fat16(32768, "R36SBOOT"));
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            fat.put("", "r36s-boot.txt", Repo.bytes("plastron/buildroot/board/r36s/r36s-boot.txt"));
            for (String o : overlays) fat.put("overlays", o, new byte[]{1});
            fat.flush();
        }
        return img;
    }

    @Test
    public void writesTheR36hsBoardAndReadsItBack() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        File img = r36s("panel-4.dtbo", "panel-4v22.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            BootLines.board(fat, r, r.board("hl-r36h-v21"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("hl-r36h-v21"));
            assertEquals("r36h", R36sBoot.handheldIn(read(fat, "r36s-boot.txt")));
            // Another board over it: the handheld's line goes
            BootLines.board(fat, r, r.board("v21"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("v21"));
            assertNull(R36sBoot.handheldIn(read(fat, "r36s-boot.txt")));
            // The R36H's board doesn't read back as the R36S's
            assertThrows(CoreException.class, () -> BootLines.checkBoard(fat, r, r.board("hl-r36h-v21")));
        }
    }

    /** A board whose light's colour is known: its zy_light= line, only where the image has its overlay */
    @Test
    public void writesTheLightsColourOfABoardThatHasOneAndReadsItBack() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        assertEquals("green", r.board("v21").light);
        assertEquals("blue", r.board("v30").light);
        assertEquals("blue", r.board("v22-2534").light);
        assertNull(r.board("v22").light);
        File img = r36s("panel-4v22.dtbo", "light-green.dtbo", "light-blue.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            BootLines.board(fat, r, r.board("v21"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("v21"));
            assertEquals("green", R36sBoot.lightIn(read(fat, "r36s-boot.txt")));
            BootLines.board(fat, r, r.board("v30"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("v30"));
            assertEquals("blue", R36sBoot.lightIn(read(fat, "r36s-boot.txt")));
            // A board whose colour is not known: the line goes
            BootLines.board(fat, r, r.board("v22"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("v22"));
            assertNull(R36sBoot.lightIn(read(fat, "r36s-boot.txt")));
            assertThrows(CoreException.class, () -> BootLines.checkBoard(fat, r, r.board("v30")));
        }
        // An image from before the lights' overlays: no line, and it installs
        File old = r36s("panel-4v22.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(old, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            BootLines.board(fat, r, r.board("v30"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("v30"));
            assertNull(R36sBoot.lightIn(read(fat, "r36s-boot.txt")));
        }
    }

    @Test
    public void writesTheR45hV22BoardAndRequiresBothOverlays() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        File img = r36s("panel-r45hv22.dtbo", "board-r45hv22.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            BootLines.board(fat, r, r.board("hl-r45h-v22"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("hl-r45h-v22"));
            String text = read(fat, "r36s-boot.txt");
            assertEquals("r45hv22", R36sBoot.panelIn(text));
            assertEquals("r36hpromax", R36sBoot.handheldIn(text));
            assertEquals("r45hv22", R36sBoot.partsIn(text));
            for (String id : new String[]{null, "hl-r45h-v22"}) {
                R36sBoot.CardLines card = new R36sBoot.CardLines("r45hv22", null, "r36hpromax", "r45hv22", null, id);
                BootLines.keepBoard(fat, r, card);
                fat.flush();
                BootLines.checkKeptBoard(fat, r, card);
                assertEquals(card, R36sBoot.cardLines(read(fat, "r36s-boot.txt")));
            }
        }
        for (String only : new String[]{"panel-r45hv22.dtbo", "board-r45hv22.dtbo"}) {
            try (RandomAccessFile f = new RandomAccessFile(r36s(only), "rw")) {
                BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
                byte[] before = fat.read("r36s-boot.txt");
                CoreException e = assertThrows(CoreException.class, () -> BootLines.board(fat, r, r.board("hl-r45h-v22")));
                assertEquals(CoreException.Kind.NO_OVERLAY, e.kind);
                assertArrayEquals(before, fat.read("r36s-boot.txt"));
                R36sBoot.CardLines card = new R36sBoot.CardLines("r45hv22", null, "r36hpromax", "r45hv22", null, "hl-r45h-v22");
                CoreException update = assertThrows(CoreException.class, () -> BootLines.keepBoard(fat, r, card));
                assertEquals(CoreException.Kind.KEPT_OLDER, update.kind);
                assertArrayEquals(before, fat.read("r36s-boot.txt"));
            }
        }
    }

    @Test
    public void writesTheR46hsBoardWithItsPartsAndReadsItBack() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        File img = r36s("panel-r46h.dtbo", "board-r46h.dtbo", "panel-4v22.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            BootLines.board(fat, r, r.board("hl-r46h-v20"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("hl-r46h-v20"));
            assertEquals("r46h", R36sBoot.partsIn(read(fat, "r36s-boot.txt")));
            // Another board over it: the parts' line goes
            BootLines.board(fat, r, r.board("v21"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("v21"));
            assertNull(R36sBoot.partsIn(read(fat, "r36s-boot.txt")));
            // An image with the V22's panel and no overlay for its parts
            CoreException e = assertThrows(CoreException.class, () -> BootLines.board(fat, r, r.board("hl-r46h-v22")));
            assertEquals(CoreException.Kind.NO_OVERLAY, e.kind);
        }
    }

    @Test
    public void writesTheRgb20sBoardWithItsPartsAndReadsItBack() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        File img = r36s("panel-rgb20s.dtbo", "board-rgb20s.dtbo", "panel-4v22.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            BootLines.board(fat, r, r.board("rgb20s"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("rgb20s"));
            assertEquals("rgb20s", R36sBoot.partsIn(read(fat, "r36s-boot.txt")));
            // Another board over it: the parts' line goes
            BootLines.board(fat, r, r.board("v21"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("v21"));
            assertNull(R36sBoot.partsIn(read(fat, "r36s-boot.txt")));
        }
        // An image with its panel and no overlay for its parts
        File older = r36s("panel-rgb20s.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(older, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            CoreException e = assertThrows(CoreException.class, () -> BootLines.board(fat, r, r.board("rgb20s")));
            assertEquals(CoreException.Kind.NO_OVERLAY, e.kind);
        }
    }

    @Test
    public void writesTheMotorAddedBesideAGenuineBoardAndReadsItBack() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        // Who can take it: genuine boards and Not sure; not a clone board, the RGB20S, the R36XX or the R36H
        assertEquals("motor", r.motor);
        assertEquals(true, r.board("v22").motorFits());
        assertEquals(true, r.board("not-sure").motorFits());
        for (String no : new String[]{"v2p1", "rgb20s", "r36xx-v21", "hl-r36h-v21"}) {
            assertEquals(no, false, r.board(no).motorFits());
        }
        File img = r36s("panel-4v22.dtbo", "board-motor.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            InstallerData.Board v22 = r.board("v22").withMotor(r.motor);
            BootLines.board(fat, r, v22);
            fat.flush();
            BootLines.checkBoard(fat, r, v22);
            String text = read(fat, "r36s-boot.txt");
            assertEquals("4v22", R36sBoot.panelIn(text));
            assertEquals("motor", R36sBoot.partsIn(text));
            // The board alone over it: the motor's line goes
            BootLines.board(fat, r, r.board("v22"));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("v22"));
            assertNull(R36sBoot.partsIn(read(fat, "r36s-boot.txt")));
            // Not sure with the motor: the card's own panel kept, the motor's line alone
            BootLines.board(fat, r, r.board("not-sure").withMotor(r.motor));
            fat.flush();
            BootLines.checkBoard(fat, r, r.board("not-sure").withMotor(r.motor));
            assertEquals("motor", R36sBoot.partsIn(read(fat, "r36s-boot.txt")));
        }
        // An image older than the motor's overlay is refused
        File older = r36s("panel-4v22.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(older, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            CoreException e = assertThrows(CoreException.class,
                    () -> BootLines.board(fat, r, r.board("v22").withMotor(r.motor)));
            assertEquals(CoreException.Kind.NO_OVERLAY, e.kind);
        }
    }

    @Test
    public void refusesABoardTheImageHasNothingFor() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        File img = r36s("panel-4.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            CoreException e = assertThrows(CoreException.class, () -> BootLines.board(fat, r, r.board("plus-v20")));
            assertEquals(CoreException.Kind.NO_OVERLAY, e.kind);
            assertEquals("overlays/panel-plus.dtbo", e.detail);
            e = assertThrows(CoreException.class, () -> BootLines.board(fat, r, r.board("not-sure")));
            assertEquals(CoreException.Kind.NO_OVERLAY, e.kind);
        }
    }

    @Test
    public void writesTheRgb20sAsItsBoardOnTheR36sImage() throws Exception {
        InstallerData d = Repo.data();
        InstallerData.Handheld rgb = d.handheld("rgb20s");
        File img = r36s("panel-rgb20s.dtbo", "board-rgb20s.dtbo", "panel-4.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            BootLines.carriedHandheld(fat, d, rgb);
            fat.flush();
            BootLines.checkCarriedHandheld(fat, d, rgb);
            String text = read(fat, "r36s-boot.txt");
            assertEquals("rgb20s", R36sBoot.panelIn(text));
            assertEquals("rgb20s", R36sBoot.partsIn(text));
            assertNull(R36sBoot.handheldIn(text));
            assertNull("no brick-boot.txt on an R36S's card", read(fat, "brick-boot.txt"));
        }
        // An image from before it: no overlays for it, refused as older, nothing written
        File older = r36s("panel-4.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(older, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            CoreException e = assertThrows(CoreException.class, () -> BootLines.carriedHandheld(fat, d, rgb));
            assertEquals(CoreException.Kind.OLDER, e.kind);
            assertNull(R36sBoot.panelIn(read(fat, "r36s-boot.txt")));
        }
    }

    @Test
    public void namesTheBrickProOnTheBricksImage() throws Exception {
        InstallerData d = Repo.data();
        for (boolean pro : new boolean[]{true, false}) {
            File img = BootFatTest.imageHead(BootFatTest.fat16(32768, "BRICKBOOT"));
            try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
                BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
                fat.put("a", "brick.dtb", new byte[]{1});
                if (pro) fat.put("a", "brickpro.dtb", new byte[]{2});
                if (pro) {
                    BootLines.carried(fat, d.carried, "brickpro");
                    fat.flush();
                    BootLines.checkCarried(fat, d.carried, "brickpro");
                    assertEquals("zy_handheld=brickpro\n", read(fat, "brick-boot.txt"));
                } else {
                    // An image from before the Brick Pro: nothing for it, nothing written
                    CoreException e = assertThrows(CoreException.class, () -> BootLines.carried(fat, d.carried, "brickpro"));
                    assertEquals(CoreException.Kind.OLDER, e.kind);
                    assertNull(read(fat, "brick-boot.txt"));
                }
            }
        }
    }

    private static final R36sBoot.CardLines CARD = new R36sBoot.CardLines("4v22", null, "r36h", "r46h", "blue", "hl-r36h-v21");

    @Test
    public void anUpdatesKeptBoardLinesGoInTheImagesFileAndReadBack() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        File img = r36s("panel-4v22.dtbo", "board-r46h.dtbo", "light-blue.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            BootLines.keepBoard(fat, r, CARD);
            fat.flush();
            BootLines.checkKeptBoard(fat, r, CARD);
            assertEquals(CARD, R36sBoot.cardLines(read(fat, "r36s-boot.txt")));
            // Not the lines read back
            assertThrows(CoreException.class,
                    () -> BootLines.checkKeptBoard(fat, r, new R36sBoot.CardLines("0", null, null, null, null, null)));
        }
    }

    @Test
    public void aValueNotInItsListOrAnOverlayTheImageLacksRefusesWithNothingWritten() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        File img = r36s("panel-4v22.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            byte[] before = fat.read("r36s-boot.txt");
            for (R36sBoot.CardLines bad : new R36sBoot.CardLines[]{
                    new R36sBoot.CardLines("nine", null, null, null, null, null),
                    new R36sBoot.CardLines("4v22", "nope", null, null, null, null),
                    new R36sBoot.CardLines("4v22", null, "r99", null, null, null),
                    new R36sBoot.CardLines("4v22", null, null, "nope", null, null),
                    new R36sBoot.CardLines("4v22", null, null, null, "pink", null)}) {
                CoreException e = assertThrows(CoreException.class, () -> BootLines.keepBoard(fat, r, bad));
                assertEquals(CoreException.Kind.KEPT_VALUE, e.kind);
                assertArrayEquals(before, fat.read("r36s-boot.txt"));
            }
            // A panel, a clone board or parts the image has no overlay for: an image older than the card's board
            for (R36sBoot.CardLines old : new R36sBoot.CardLines[]{
                    new R36sBoot.CardLines("4", null, null, null, null, null),
                    new R36sBoot.CardLines(null, "v3pa", null, null, null, null),
                    new R36sBoot.CardLines("4v22", null, null, "r46h", null, null)}) {
                CoreException e = assertThrows(CoreException.class, () -> BootLines.keepBoard(fat, r, old));
                assertEquals(CoreException.Kind.KEPT_OLDER, e.kind);
                assertArrayEquals(before, fat.read("r36s-boot.txt"));
            }
        }
    }

    @Test
    public void aLightWithoutItsOverlayAndAnUnknownBoardIdAreDroppedAndTheUpdateGoesOn() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        File img = r36s("panel-4v22.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            R36sBoot.CardLines c = new R36sBoot.CardLines("4v22", null, null, null, "green", "board-of-the-future");
            BootLines.keepBoard(fat, r, c);
            fat.flush();
            BootLines.checkKeptBoard(fat, r, c);
            String text = read(fat, "r36s-boot.txt");
            assertEquals("4v22", R36sBoot.panelIn(text));
            assertNull(R36sBoot.lightIn(text));
            assertNull(R36sBoot.boardIdIn(text));
        }
    }

    @Test
    public void aCardWithNoLinesWritesNothing() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        File img = r36s();
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            byte[] before = fat.read("r36s-boot.txt");
            BootLines.keepBoard(fat, r, null);
            BootLines.checkKeptBoard(fat, r, null);
            assertArrayEquals(before, fat.read("r36s-boot.txt"));
        }
    }

    /** A card whose boot partition holds r36s-boot.txt: the lines it has, read from the card's own bytes */
    @Test
    public void aCardsOwnBootFileSaysWhichBoardLinesItHas() throws Exception {
        InstallerData d = Repo.data();
        InstallerData.R36s r = d.r36s;
        String label = d.handheld("r36s").bootLabel;
        File img = r36s("panel-4v22.dtbo", "board-r46h.dtbo");
        try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
            BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
            BootLines.keepBoard(fat, r, new R36sBoot.CardLines("4v22", null, "r36h", "r46h", null, "hl-r36h-v21"));
            fat.flush();
        }
        byte[] bytes = java.nio.file.Files.readAllBytes(img.toPath());
        CardProbe.Disk disk = disk(bytes);
        CardProbe.Card card = CardProbe.read(disk, java.util.Collections.singletonList(label));
        assertEquals(label, card.system);
        assertEquals(new R36sBoot.CardLines("4v22", null, "r36h", "r46h", null, "hl-r36h-v21"), CardProbe.boardLinesOf(disk, card, r));
        // A card whose file sets none of them, or no system, or no handheld data: nothing, no error
        byte[] bare = java.nio.file.Files.readAllBytes(r36s().toPath());
        CardProbe.Disk bareDisk = disk(bare);
        assertNull(CardProbe.boardLinesOf(bareDisk, CardProbe.read(bareDisk, java.util.Collections.singletonList(label)), r));
        assertNull(CardProbe.boardLinesOf(disk, CardProbe.read(disk, java.util.Collections.emptyList()), r));
        assertNull(CardProbe.boardLinesOf(disk, card, null));
    }

    /**
     * A Brick card whose brick-boot.txt names the Brick Pro is the Brick Pro's card, as carried.rs's
     * named_on reads it: the last line wins, and no other name makes it another handheld's
     */
    @Test
    public void aCardThatNamesTheBrickProIsTheBrickPros() throws Exception {
        InstallerData d = Repo.data();
        assertEquals("brickpro", d.carried.named("zy_handheld=brickpro\n"));
        assertEquals("brickpro", d.carried.named("zy_handheld=brick\nzy_handheld=brickpro\n"));
        assertNull(d.carried.named("# zy_handheld=brickpro\n"));
        String label = d.handheld("brick").bootLabel;
        for (String line : new String[]{"zy_handheld=brickpro\n", null, "", "zy_handheld=brick\n", "zy_handheld=pixel2\n", "zy_handheld=rgb20s\n"}) {
            File img = BootFatTest.imageHead(BootFatTest.fat16(32768, label));
            try (RandomAccessFile f = new RandomAccessFile(img, "rw")) {
                BootFat fat = BootFat.open(f, BootFatTest.PART_AT);
                fat.put("a", "brick.dtb", new byte[]{1});
                if (line != null) fat.put("", "brick-boot.txt", line.getBytes(StandardCharsets.UTF_8));
                fat.flush();
            }
            CardProbe.Disk disk = disk(java.nio.file.Files.readAllBytes(img.toPath()));
            CardProbe.Card card = CardProbe.read(disk, java.util.Collections.singletonList(label));
            assertEquals(label, card.system);
            String want = "zy_handheld=brickpro\n".equals(line) ? "brickpro" : null;
            assertEquals(String.valueOf(line), want, CardProbe.carriedOf(disk, card, d, "brick"));
            // Read for another system, or with no system: none
            assertNull(CardProbe.carriedOf(disk, card, d, "pixel2"));
            assertNull(CardProbe.carriedOf(disk, card, d, null));
        }
    }

    /** A card's bytes as a Disk */
    private static CardProbe.Disk disk(byte[] bytes) {
        return new CardProbe.Disk() {
            public byte[] read(long offset, int length) {
                return java.util.Arrays.copyOfRange(bytes, (int) offset, (int) offset + length);
            }

            public long size() {
                return bytes.length;
            }
        };
    }
}
