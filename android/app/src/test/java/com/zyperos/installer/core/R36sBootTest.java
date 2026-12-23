package com.zyperos.installer.core;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import org.junit.Test;

/** The desktop installer's r36s.rs tests of the board line, on the card's own r36s-boot.txt */
public class R36sBootTest {
    private static List<String> lines(String text) {
        List<String> out = new ArrayList<>(Arrays.asList(text.split("\n", -1)));
        if (!out.isEmpty() && out.get(out.size() - 1).isEmpty()) out.remove(out.size() - 1);
        for (int i = 0; i < out.size(); i++) {
            String l = out.get(i);
            if (l.endsWith("\r")) out.set(i, l.substring(0, l.length() - 1));
        }
        return out;
    }

    private static int count(String text, String part) {
        int n = 0;
        for (int at = text.indexOf(part); at >= 0; at = text.indexOf(part, at + 1)) n++;
        return n;
    }

    @Test
    public void writesThePanelWhereTheHelpSays() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        String cards = Repo.text("plastron/buildroot/board/r36s/" + r.bootTxt);
        assertNull("the card as built picks none", R36sBoot.panelIn(cards));
        String text = R36sBoot.withBoard(r, cards, "4v22");
        assertEquals("4v22", R36sBoot.panelIn(text));
        // One line more, right under the example, and nothing else changed
        List<String> l = lines(text);
        int at = l.indexOf("#zy_panel=0");
        assertEquals("zy_panel=4v22", l.get(at + 1));
        List<String> without = new ArrayList<>(l);
        without.remove(at + 1);
        assertEquals(lines(cards), without);
        // Picked again: the line replaced, never two
        String again = R36sBoot.withBoard(r, text, "0");
        assertEquals("0", R36sBoot.panelIn(again));
        assertEquals(1, count(again, "\nzy_panel="));
        assertEquals(R36sBoot.withBoard(r, cards, "0"), again);
    }

    @Test
    public void writesACloneBoardWhereTheHelpSays() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        String cards = Repo.text("plastron/buildroot/board/r36s/" + r.bootTxt);
        assertNull(R36sBoot.cloneIn(cards));
        String text = R36sBoot.withBoard(r, cards, "v3pa");
        assertEquals("v3pa", R36sBoot.cloneIn(text));
        assertNull(R36sBoot.panelIn(text));
        List<String> l = lines(text);
        int at = -1;
        for (int i = 0; i < l.size() && at < 0; i++) if (l.get(i).startsWith("#zy_clone=")) at = i;
        assertEquals("zy_clone=v3pa", l.get(at + 1));
        List<String> without = new ArrayList<>(l);
        without.remove(at + 1);
        assertEquals(lines(cards), without);
        // A board is a panel or a clone: picking one takes the other out
        String panel = R36sBoot.withBoard(r, text, "4");
        assertNull(R36sBoot.cloneIn(panel));
        assertEquals("4", R36sBoot.panelIn(panel));
        assertEquals(R36sBoot.withBoard(r, cards, "4"), panel);
        String back = R36sBoot.withBoard(r, panel, "g80p9");
        assertEquals("g80p9", R36sBoot.cloneIn(back));
        assertNull(R36sBoot.panelIn(back));
        assertEquals(R36sBoot.withBoard(r, cards, "g80p9"), back);
        // Not fooled by a longer key, nor by a comment
        assertNull(R36sBoot.cloneIn("zy_clones=v2p1\n#zy_clone=v2p1\n"));
        assertEquals("zy_clone=v2p1\n", R36sBoot.withBoard(r, "zy_clone=v1p3a\nzy_panel=0\n", "v2p1"));
        assertEquals("overlays/clone-v2p1.dtbo", R36sBoot.overlayOf(r, "v2p1"));
        assertEquals("overlays/panel-4v22.dtbo", R36sBoot.overlayOf(r, "4v22"));
    }

    /** The R36H's boards name it, a line under its own example; another board takes it out */
    @Test
    public void namesTheR36hOnItsBoardsAndOnNoOther() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        String cards = Repo.text("plastron/buildroot/board/r36s/" + r.bootTxt);
        assertNull("the card as built names none", R36sBoot.handheldIn(cards));
        String text = R36sBoot.forBoard(r, cards, r.board("hl-r36h-v21"));
        assertEquals("4v22", R36sBoot.panelIn(text));
        assertEquals("r36h", R36sBoot.handheldIn(text));
        List<String> l = lines(text);
        int at = l.indexOf("#zy_handheld=r36h");
        assertEquals("zy_handheld=r36h", l.get(at + 1));
        List<String> without = new ArrayList<>(l);
        without.remove(at + 1);
        assertEquals(lines(R36sBoot.withBoard(r, cards, "4v22")), without);
        // A card made again for another board names no handheld: an R36S, a clone, a panel, the Plus
        for (String other : new String[]{"v21", "v2p1", "panel-4", "plus-v20"}) {
            String again = R36sBoot.forBoard(r, text, r.board(other));
            assertNull(other, R36sBoot.handheldIn(again));
        }
        // And for the R36H again: one line, never two
        String twice = R36sBoot.forBoard(r, text, r.board("hl-r36h-v20"));
        assertEquals(1, count(twice, "\nzy_handheld="));
        assertEquals("4", R36sBoot.panelIn(twice));
        assertEquals("zy_panel=4\nzy_handheld=r36h\n", R36sBoot.withHandheld("zy_panel=4\n", "r36h"));
        assertEquals("zy_panel=4\n", R36sBoot.withHandheld("zy_handheld=r36h\nzy_panel=4\n", null));
    }

    /** The Powkiddy RGB20S's board: its panel and its own parts, no handheld's line; another board takes them out */
    @Test
    public void writesTheRgb20sPartsAndTakesThemOut() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        String cards = Repo.text("plastron/buildroot/board/r36s/" + r.bootTxt);
        assertNull("the card as built names none", R36sBoot.partsIn(cards));
        String text = R36sBoot.forBoard(r, cards, r.board("rgb20s"));
        assertEquals("rgb20s", R36sBoot.panelIn(text));
        assertNull(R36sBoot.handheldIn(text));
        assertEquals("rgb20s", R36sBoot.partsIn(text));
        assertEquals(1, count(text, "\nzy_board="));
        for (String other : new String[]{"v21", "hl-r36h-v21", "v2p1", "panel-4", "plus-v20"}) {
            assertNull(other, R36sBoot.partsIn(R36sBoot.forBoard(r, text, r.board(other))));
        }
        assertEquals(text, R36sBoot.forBoard(r, text, r.board("rgb20s")));
        assertEquals("zy_panel=rgb20s\nzy_board=rgb20s\n", R36sBoot.withParts("zy_panel=rgb20s\n", "rgb20s"));
        assertEquals("zy_panel=4\n", R36sBoot.withParts("zy_board=rgb20s\nzy_panel=4\n", null));
    }

    /** The R46H's boards: their panel, the handheld and their own parts; another board takes them out */
    @Test
    public void writesTheR45hV22PartsAndTakesThemOut() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        String cards = Repo.text("plastron/buildroot/board/r36s/" + r.bootTxt);
        String text = R36sBoot.forBoard(r, cards, r.board("hl-r45h-v22"));
        assertEquals("r45hv22", R36sBoot.panelIn(text));
        assertEquals("r36hpromax", R36sBoot.handheldIn(text));
        assertEquals("r45hv22", R36sBoot.partsIn(text));
        assertNull(R36sBoot.boardIdIn(text)); // Android selection does not write a desktop board id.
        String other = R36sBoot.forBoard(r, text, r.board("v12-panel4"));
        assertEquals("4", R36sBoot.panelIn(other));
        assertNull(R36sBoot.handheldIn(other));
        assertNull(R36sBoot.partsIn(other));
    }

    @Test
    public void writesTheR46hsPartsAndTakesThemOut() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        String cards = Repo.text("plastron/buildroot/board/r36s/" + r.bootTxt);
        assertNull("the card as built names none", R36sBoot.partsIn(cards));
        String text = R36sBoot.forBoard(r, cards, r.board("hl-r46h-v20"));
        assertEquals("r46h", R36sBoot.panelIn(text));
        assertEquals("r46h", R36sBoot.handheldIn(text));
        assertEquals("r46h", R36sBoot.partsIn(text));
        List<String> l = lines(text);
        // Its line after the first example of its own, as the RGB20S's
        int at = 0;
        while (!l.get(at).startsWith("#zy_board=")) at++;
        assertEquals("zy_board=r46h", l.get(at + 1));
        String v22 = R36sBoot.forBoard(r, text, r.board("hl-r46h-v22"));
        assertEquals("r46hv22", R36sBoot.panelIn(v22));
        assertEquals("r46hv22", R36sBoot.partsIn(v22));
        assertEquals(1, count(v22, "\nzy_board="));
        for (String other : new String[]{"v21", "hl-r36h-v21", "v2p1", "panel-r46h"}) {
            assertNull(other, R36sBoot.partsIn(R36sBoot.forBoard(r, text, r.board(other))));
        }
        assertEquals("zy_panel=r46h\nzy_board=r46h\n", R36sBoot.withParts("zy_panel=r46h\n", "r46h"));
        assertEquals("zy_panel=4\n", R36sBoot.withParts("zy_board=r46h\nzy_panel=4\n", null));
    }

    @Test
    public void writesThePanelInAnyFile() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        assertEquals("zy_panel=2\n", R36sBoot.withBoard(r, "", "2"));
        assertEquals("zy_dtb=x.dtb\nzy_panel=2\n", R36sBoot.withBoard(r, "zy_dtb=x.dtb", "2"));
        assertEquals("zy_audio=SPK\nzy_panel=3\n", R36sBoot.withBoard(r, "zy_panel=1\nzy_audio=SPK\n", "3"));
        assertEquals("# a\r\n#zy_panel=0\r\nzy_panel=4\r\n", R36sBoot.withBoard(r, "# a\r\n#zy_panel=0\r\nzy_panel=1\r\n", "4"));
        assertEquals("#zy_panel=0\nzy_panel=4\n", R36sBoot.withBoard(r, "#zy_panel=0", "4"));
        assertEquals("the last one, as env import", "4v22", R36sBoot.panelIn("zy_panel=1\n  zy_panel=4v22 \n#zy_panel=0\n"));
        assertNull(R36sBoot.panelIn("#zy_panel=1\n # zy_panel=2\n"));
    }

    @Test
    public void namesTheLightsColourWhereTheHelpSays() throws Exception {
        String cards = Repo.text("plastron/buildroot/board/r36s/r36s-boot.txt");
        assertNull("the card as built names none", R36sBoot.lightIn(cards));
        String text = R36sBoot.withLight(cards, "blue");
        assertEquals("blue", R36sBoot.lightIn(text));
        assertTrue("after the first example of its line", text.contains("\n#zy_light=green\nzy_light=blue\n"));
        assertNull(R36sBoot.lightIn(R36sBoot.withLight(text, null)));
        assertEquals(cards, R36sBoot.withLight(text, null));
        assertEquals("zy_panel=4v22\nzy_light=green\n", R36sBoot.withLight("zy_panel=4v22\nzy_light=blue\n", "green"));
    }

    @Test
    public void readsTheSixLinesACardHas() {
        assertNull(R36sBoot.cardLines("# nothing\n#zy_panel=0\nzy_panel=\nother=1\n"));
        R36sBoot.CardLines c = R36sBoot.cardLines(
                "zy_panel=2\n#zy_panel=0\nzy_panel=4v22\r\nzy_clone=v3pa\nzy_handheld=r36h\nzy_board=r46h\n zy_light=blue\nzy_board_id=v21\n");
        assertEquals(new R36sBoot.CardLines("4v22", "v3pa", "r36h", "r46h", "blue", "v21"), c);
        // One line is enough, and zy_board is not zy_board_id
        assertEquals(new R36sBoot.CardLines(null, null, null, null, null, "v21"), R36sBoot.cardLines("zy_board_id=v21\n"));
        assertEquals(new R36sBoot.CardLines(null, null, null, "r46h", null, null), R36sBoot.cardLines("zy_board=r46h\n"));
    }

    @Test
    public void theCardsLinesGoUnderTheirExamplesAndNothingElseChanges() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        String image = Repo.text("plastron/buildroot/board/r36s/" + r.bootTxt);
        R36sBoot.CardLines c = new R36sBoot.CardLines("4v22", null, "r36h", "r46h", "blue", "hl-r36h-v21");
        String text = R36sBoot.keep(image, c);
        assertEquals(c, R36sBoot.cardLines(text));
        List<String> l = lines(text);
        assertEquals("zy_panel=4v22", l.get(l.indexOf("#zy_panel=0") + 1));
        assertEquals("zy_handheld=r36h", l.get(l.indexOf("#zy_handheld=r36h") + 1));
        assertEquals("zy_board_id=hl-r36h-v21", l.get(l.size() - 1));
        // Taking the five lines out leaves the image's own file
        List<String> rest = new ArrayList<>(l);
        rest.removeIf(x -> x.startsWith("zy_panel=4v22") || x.startsWith("zy_handheld=r36h") || x.startsWith("zy_board=r46h")
                || x.startsWith("zy_light=blue") || x.startsWith("zy_board_id="));
        assertEquals(lines(image), rest);
        // Again is the same, and the file's own line ends stay
        assertEquals(text, R36sBoot.keep(text, c));
        assertEquals("a=1\r\n#zy_panel=\r\nzy_panel=4\r\n", R36sBoot.keep("a=1\r\n#zy_panel=\r\n", new R36sBoot.CardLines("4", null, null, null, null, null)));
        // A key the card has no line for stays as the image has it
        assertEquals("zy_clone=v3pa\nzy_panel=0\n", R36sBoot.keep("zy_clone=v3pa\n", new R36sBoot.CardLines("0", null, null, null, null, null)));
    }
}
