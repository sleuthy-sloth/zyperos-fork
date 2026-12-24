package com.zyperos.installer.core;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.List;

/**
 * What the card in a reader has, from its own bytes, for the Card step's row: the handheld whose
 * system its boot partition names, whether its first start has made the games partition, and the
 * name its games partition (or its largest) gives it. The desktop installer's cards.rs reads the
 * same from the system's list of disks (a card's boot partition's label, its partitions' labels);
 * a phone has no such list for a card in a USB reader, so the card's table and the labels on its
 * partitions are read here. Nothing is written. Plain Java, no Android: the unit tests hold it.
 */
public final class CardProbe {
    /** The card's bytes, read from any byte */
    public interface Disk {
        byte[] read(long offset, int length) throws IOException;

        long size();
    }

    public static final class Card {
        /** The boot label of the system on it (PX2BOOT...), or null for a card with no ZyperOS */
        public final String system;
        /** False for a ZyperOS card whose first start, which makes its games partition, is still to come */
        public final boolean started;
        /** The label of its games partition, or of its largest one for a card with no ZyperOS; null for none */
        public final String label;

        /** Where its boot partition starts, in bytes, for a ZyperOS card; -1 for the rest */
        public final long bootStart;

        Card(String system, boolean started, String label) {
            this(system, started, label, -1);
        }

        Card(String system, boolean started, String label, long bootStart) {
            this.system = system;
            this.started = started;
            this.label = label;
            this.bootStart = bootStart;
        }
    }

    /** The games partition's label: ZYPEROS, or TORTOS on a card made before ZyperOS (cards.rs, is_games) */
    static boolean isGames(String label) {
        return "ZYPEROS".equals(label) || "TORTOS".equals(label);
    }

    private CardProbe() {
    }

    private static long u32(byte[] b, int o) {
        return (b[o] & 0xFFL) | (b[o + 1] & 0xFFL) << 8 | (b[o + 2] & 0xFFL) << 16 | (b[o + 3] & 0xFFL) << 24;
    }

    /**
     * An exFAT volume's label, from its root directory's label entry (type 0x83: its length in
     * characters, then UTF-16LE); null for a volume that isn't exFAT or has no label. Only the
     * root directory's first entries are read: the label is among them, after the allocation
     * bitmap and the up-case table at most.
     */
    static String exfatLabel(Disk d, long at, byte[] boot) throws IOException {
        if (boot.length < 512 || !"EXFAT   ".equals(new String(boot, 3, 8, StandardCharsets.US_ASCII))) return null;
        int sectorShift = boot[108] & 0xFF;
        int clusterShift = boot[109] & 0xFF;
        if (sectorShift < 9 || sectorShift > 12 || clusterShift > 25 - sectorShift) return null;
        long heap = u32(boot, 88);
        long root = u32(boot, 96);
        if (root < 2) return null;
        long rootAt = at + ((heap + ((root - 2) << clusterShift)) << sectorShift);
        int length = (int) Math.min(4096, 1L << (sectorShift + clusterShift));
        if (rootAt + length > d.size()) return null;
        byte[] dir = d.read(rootAt, length);
        for (int e = 0; e + 32 <= dir.length; e += 32) {
            int type = dir[e] & 0xFF;
            if (type == 0x00) return null;
            if (type == 0x83) {
                int chars = Math.min(dir[e + 1] & 0xFF, 11);
                return new String(dir, e + 2, chars * 2, StandardCharsets.UTF_16LE);
            }
        }
        return null;
    }

    /**
     * Whether a sector is a FAT or exFAT volume's first: its jump to the boot code (EB xx 90, or
     * E9) and a volume's name for itself (exFAT's, or a FAT's extended boot record)
     */
    static boolean isVolume(byte[] b) {
        if (b.length < 512) return false;
        boolean jump = ((b[0] & 0xFF) == 0xEB && (b[2] & 0xFF) == 0x90) || (b[0] & 0xFF) == 0xE9;
        boolean named = "EXFAT   ".equals(new String(b, 3, 8, StandardCharsets.US_ASCII)) || UpdatePlanner.fatLabel(b) != null;
        return jump && named;
    }

    /** A volume's label, FAT's or exFAT's, from its first sector; null for none */
    static String label(Disk d, long at) throws IOException {
        if (at + 512 > d.size()) return null;
        byte[] boot = d.read(at, 512);
        String fat = UpdatePlanner.fatLabel(boot);
        if (fat != null) return fat.isEmpty() || "NO NAME".equals(fat) ? null : fat;
        String ex = exfatLabel(d, at, boot);
        return ex == null || ex.isEmpty() ? null : ex;
    }

    /**
     * The card on {@code d}. {@code labels} are the boot labels a ZyperOS card's first partition
     * may have (each handheld's that has an image of its own).
     */
    public static Card read(Disk d, List<String> labels) throws IOException {
        int head = (int) Math.min(UpdatePlanner.HEAD, d.size());
        byte[] first0 = d.read(0, head);
        // A card formatted whole, with no table: its first sector is a volume's, whose boot
        // signature an MBR has too
        List<UpdatePlanner.Partition> table = isVolume(first0) ? null : UpdatePlanner.table(first0);
        if (table == null || table.stream().allMatch(p -> p == null)) {
            // No table: the whole card is one volume, or nothing this reads
            return new Card(null, true, label(d, 0));
        }
        String system = null;
        long bootStart = -1;
        String games = null;
        String largest = null;
        long largestSectors = -1;
        boolean first = true;
        for (UpdatePlanner.Partition p : table) {
            if (p == null) continue;
            String l = label(d, p.start * UpdatePlanner.SECTOR);
            // The boot partition is the first: its label names the system
            if (first && l != null && labels.contains(l)) {
                system = l;
                bootStart = p.start * UpdatePlanner.SECTOR;
            }
            first = false;
            if (isGames(l) && games == null) games = l;
            if (p.sectors > largestSectors) {
                largestSectors = p.sectors;
                largest = l;
            }
        }
        if (system != null) return new Card(system, games != null, games, bootStart);
        return new Card(null, true, largest);
    }

    /** The most of a card's boot file read for its panel line (the desktop's panels.rs, MAX_TXT) */
    public static final long MAX_BOOT_TXT = 64 * 1024;

    /**
     * The row of {@code panels} the card's own boot file picks (PanelBoot.rowIn), read from its boot
     * partition with the FAT reader the writer's image edit uses: what an update keeps. Null for a
     * card with no ZyperOS, no boot file, no line, a boot file over MAX_BOOT_TXT, or a boot partition
     * this can't read: the card's
     * reading goes on without it.
     */
    public static String panelOf(Disk d, Card card, InstallerData.Panels panels) {
        if (card.system == null || card.bootStart < 0 || panels == null) return null;
        try {
            // A boot file is a few KB: one the card says is bigger is no line at all
            byte[] file = BootFat.open(d, card.bootStart).read(panels.bootTxt, MAX_BOOT_TXT);
            if (file == null) return null;
            InstallerData.Panel row = PanelBoot.rowIn(panels, new String(file, StandardCharsets.UTF_8));
            return row == null ? null : row.id;
        } catch (IOException | RuntimeException e) {
            return null;
        }
    }

    /**
     * The handheld the card is for by the file at its boot partition's top that names one its
     * system's image carries (installer-data.json's "carried": the Brick Pro's brick-boot.txt on a
     * Brick card), as carried.rs's named_on reads it, so an update keeps its line: read as the
     * Brick's, the update wrote the Brick's boot partition over it, and the Brick Pro started with
     * the Brick's keys. {@code system} is the handheld the boot label names. Null for no file, no
     * line, a name that isn't such a handheld, a file over MAX_BOOT_TXT, or a boot partition this
     * can't read.
     */
    public static String carriedOf(Disk d, Card card, InstallerData data, String system) {
        if (card.system == null || card.bootStart < 0 || system == null) return null;
        try {
            byte[] file = BootFat.open(d, card.bootStart).read(data.carried.bootTxt, MAX_BOOT_TXT);
            if (file == null) return null;
            String id = data.carried.named(new String(file, StandardCharsets.UTF_8));
            InstallerData.Handheld h = id == null ? null : data.handheld(id);
            return h != null && h.carried() && system.equals(h.carriedBy) && h.board == null ? h.id : null;
        } catch (IOException | RuntimeException e) {
            return null;
        }
    }

    /**
     * The six board lines the card's own r36s-boot.txt gives (R36sBoot.cardLines), read from its boot
     * partition the same capped way: what an update of an R36S keeps. Null for a card with no ZyperOS,
     * no such file, none of the lines, a file over MAX_BOOT_TXT, or a boot partition this can't read.
     */
    public static R36sBoot.CardLines boardLinesOf(Disk d, Card card, InstallerData.R36s r36s) {
        if (card.system == null || card.bootStart < 0 || r36s == null) return null;
        try {
            byte[] file = BootFat.open(d, card.bootStart).read(r36s.bootTxt, MAX_BOOT_TXT);
            return file == null ? null : R36sBoot.cardLines(new String(file, StandardCharsets.UTF_8));
        } catch (IOException | RuntimeException e) {
            return null;
        }
    }
}
