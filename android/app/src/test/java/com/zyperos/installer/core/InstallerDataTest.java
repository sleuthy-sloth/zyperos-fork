package com.zyperos.installer.core;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import org.junit.Test;

/**
 * The app's data reads, and says what the repository says: each handheld config/handhelds has,
 * carried by the image it says, released when config/devices has that image, and each board's
 * value one the card has an overlay for, and its handheld one the card may name.
 * make check-installer-data holds the file to tools/installer-data.py, and the desktop's cargo
 * tests hold it to their tables.
 */
public class InstallerDataTest {
    private static List<String> ids(String text) {
        List<String> out = new ArrayList<>();
        for (String l : text.split("\n")) {
            String t = l.split("#", 2)[0].trim();
            if (!t.isEmpty()) out.add(t);
        }
        return out;
    }

    /** config/handhelds: each handheld, and the image that carries it ("id image") */
    private static java.util.Map<String, String> carriers() throws Exception {
        java.util.Map<String, String> out = new java.util.LinkedHashMap<>();
        for (String l : Repo.text("config/handhelds").split("\n")) {
            String[] w = l.split("#", 2)[0].trim().split("\\s+");
            if (!w[0].isEmpty()) out.put(w[0], w.length > 1 ? w[1] : w[0]);
        }
        return out;
    }

    /**
     * Where handheld {@code id}'s card has its boot loader, in bytes: the u-boot partition's offset
     * in the genimage.cfg of the plastron board whose flavor builds it (DEVICE={@code id})
     */
    private static long bootLoaderAt(String id) throws Exception {
        java.io.File boards = new java.io.File(Repo.root(), "plastron/buildroot/board");
        Long found = null;
        for (java.io.File board : boards.listFiles()) {
            java.io.File[] flavors = board.listFiles((dir, name) -> name.endsWith(".flavor"));
            if (flavors == null) continue;
            for (java.io.File f : flavors) {
                String dir = "plastron/buildroot/board/" + board.getName() + "/";
                String flavor = Repo.text(dir + f.getName());
                if (!java.util.Arrays.asList(flavor.split("\n")).contains("DEVICE=" + id)) continue;
                String cfg = Repo.text(dir + "genimage.cfg");
                String block = cfg.substring(cfg.indexOf("partition u-boot {"));
                java.util.regex.Matcher m = java.util.regex.Pattern.compile("offset = (\\d+)K")
                        .matcher(block.substring(0, block.indexOf('}')));
                assertTrue(id, m.find());
                assertNull(id + ": two flavors build it", found);
                found = Long.parseLong(m.group(1)) * 1024;
            }
        }
        assertNotNull(id + ": no flavor builds it", found);
        return found;
    }

    @Test
    public void theHandheldsAreTheRepositorys() throws Exception {
        InstallerData d = Repo.data();
        java.util.Map<String, String> carriers = carriers();
        List<String> released = ids(Repo.text("config/devices"));
        Set<String> labels = new HashSet<>();
        for (InstallerData.Handheld h : d.handhelds) {
            // Each one config/handhelds has, carried by the image it says
            assertTrue(h.id, carriers.containsKey(h.id));
            String image = carriers.get(h.id);
            assertEquals(h.id, image.equals(h.id) ? "" : image, h.carriedBy);
            assertEquals(h.id, image, d.imageOf(h).id);
            // Released when a release carries its image; written as that image's handheld
            assertEquals(h.id, released.contains(image), h.released);
            assertEquals(h.id, d.imageOf(h).bootLabel, h.bootLabel);
            // Its update starts at its image's boot loader, where that image's card layout has it;
            // its closed files are its image's
            assertEquals(h.id, bootLoaderAt(image), h.updateSkip);
            assertEquals(h.id, d.imageOf(h).closed, h.closed);
            assertEquals(d.imageOf(h), d.byBootLabel(h.bootLabel));
            if (!h.carried()) assertTrue(h.id, labels.add(h.bootLabel));
        }
        assertEquals("brick", d.imageOf(d.handheld("brickpro")).id);
        assertEquals("a/brickpro.dtb", d.carried.treeOf("brickpro"));
        assertEquals("zy_handheld=brickpro\n", d.carried.text("brickpro"));
        assertNull(d.handheld("brickpro").board);
        // The RGB20S rides on the R36S's image as its board there, by its id
        assertEquals("r36s", d.imageOf(d.handheld("rgb20s")).id);
        assertEquals("rgb20s", d.handheld("rgb20s").board);
        assertFalse(d.handheld("rgb20s").boards);
        for (InstallerData.Handheld h : d.handhelds) {
            assertEquals(h.id, h.board != null, h.carried() && d.imageOf(h).boards);
            if (h.board != null) assertEquals(h.id, h.board);
            if (h.board != null) assertNotNull(d.r36s.board(h.board));
        }
        assertEquals(2, d.updateThrough);
        assertNull(d.byBootLabel("ZYPEROS"));
        assertEquals("ZyperOS", d.flashDriveVendor);
        assertEquals("SHA256SUMS", d.sumsName);
    }

    @Test
    public void eachBoardHasAPanelOrACloneTheCardHas() throws Exception {
        InstallerData.R36s r = Repo.data().r36s;
        assertEquals("not-sure", r.boards.get(0).id);
        assertNull(r.boards.get(0).value());
        Set<String> ids = new HashSet<>();
        for (InstallerData.Board b : r.boards.subList(1, r.boards.size())) {
            assertTrue(b.id, ids.add(b.id));
            assertNotNull(b.id, b.value());
            assertTrue(b.id, r.known(b.value()));
            assertEquals(b.id, "clone".equals(b.group), b.clone != null);
            assertFalse(b.id, b.tested && b.clone == null);
        }
        for (String c : r.clones) assertFalse(c, r.panels.contains(c));
        // The R36H's boards name it; the R36S Plus's panel is its own
        assertEquals("r36h", r.board("hl-r36h-v21").handheld);
        assertEquals("4v22", r.board("hl-r36h-v21").value());
        assertNull(r.board("v21").handheld);
        assertEquals("plus", r.board("plus-v20").value());
        for (InstallerData.Board b : r.boards) assertTrue(b.id, b.handheld == null || r.handhelds.contains(b.handheld));
        // The Powkiddy RGB20S's board: its panel, which names it, and its own parts
        assertEquals("rgb20s", r.board("rgb20s").value());
        assertEquals("rgb20s", r.board("rgb20s").parts);
        assertNull(r.board("rgb20s").handheld);
        assertNull(r.board("hl-r36h-v21").parts);
        // The R36XX's board: its panel and the power for its own Wi-Fi chip
        assertEquals("4v22", r.board("r36xx-v21").value());
        assertEquals("r36xx", r.board("r36xx-v21").parts);
        // The R46H's boards name it, their panels and their own parts
        assertEquals("r46h", r.board("hl-r46h-v20").handheld);
        assertEquals("r46h", r.board("hl-r46h-v20").parts);
        assertEquals("r46hv22", r.board("hl-r46h-v22").value());
        assertEquals("r46hv22", r.board("hl-r46h-v22").parts);
        assertEquals("r45hv22", r.board("hl-r45h-v22").value());
        assertEquals("r36hpromax", r.board("hl-r45h-v22").handheld);
        assertEquals("r45hv22", r.board("hl-r45h-v22").parts);
        for (InstallerData.Board b : r.boards) assertTrue(b.id, b.parts == null || r.boardParts.contains(b.parts));
        for (InstallerData.Board b : r.boards) assertTrue(b.id, b.parts == null || r.boardParts.contains(b.parts));
        assertTrue(r.panels.contains(r.defaultPanel));
        assertEquals("v2p1", r.board("v2p1").value());
        assertEquals("4v22", r.board("v22").value());
    }

    @Test
    public void theHomesSystemsAreConfigSystemsCfgs() throws Exception {
        InstallerData d = Repo.data();
        List<String> cfg = new ArrayList<>();
        List<String> names = new ArrayList<>();
        for (String l : Repo.text("config/systems.cfg").split("\n")) {
            if (!l.startsWith("sys|")) continue;
            String[] f = l.split("\\|");
            names.add(f[1].trim());
            cfg.add(f[4].trim());
        }
        List<String> tags = new ArrayList<>();
        List<String> have = new ArrayList<>();
        for (InstallerData.HomeSystem s : d.systems) {
            tags.add(s.tag);
            have.add(s.name);
        }
        assertEquals(cfg, tags);
        assertEquals(names, have);
        assertTrue(d.systems.get(d.systems.size() - 1).app);
        assertEquals("zyperos-home.txt", d.home.file);
        assertEquals("hidden=", d.home.key);
        assertTrue(d.handheld("pixel2").ports);
        assertEquals("TG4040 only", d.handheld("brickpro").note);
    }

    /** Two handhelds' units come with one of two screen panels: the first row is the card's own default */
    @Test
    public void theScreenPanelsOfTheHandheldsThatHaveThem() throws Exception {
        InstallerData d = Repo.data();
        InstallerData.Panels g = d.panels("g350");
        assertEquals("g350-boot.txt", g.bootTxt);
        assertEquals("zy_panel", g.key);
        assertEquals(2, g.rows.size());
        assertEquals("g350-panel0", g.rows.get(0).id);
        assertNull(g.rows.get(0).panel);
        assertFalse(g.rows.get(0).writes());
        assertEquals("1", g.rows.get(1).panel);
        assertEquals("overlays/panel-1.dtbo", g.rows.get(1).file);
        assertTrue(g.rows.get(1).writes());
        InstallerData.Panels s = d.panels("rg35xxsp");
        assertEquals("rg35xxsp-boot.txt", s.bootTxt);
        assertNull(s.rows.get(0).panel);
        assertEquals("v2", s.rows.get(1).panel);
        assertEquals("a/rg35xxsp-v2panel.dtb", s.rows.get(1).file);
        assertEquals("rg35xxsp-v2", s.row("rg35xxsp-v2").id);
        assertNull(s.row("g350-panel1"));
        // The rest have none to pick
        assertNull(d.panels("pixel2"));
        assertNull(d.panels("r36s"));
        assertNull(d.panels(null));
    }
}
