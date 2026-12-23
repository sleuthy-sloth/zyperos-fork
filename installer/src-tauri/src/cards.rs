// The cards in this computer, and what is on each.
//
// A card is a whole disk that is removable media: an SD card in a reader, or
// a flash drive. Fixed disks are never offered, external ones included, so a
// backup drive can't be picked by mistake. On a Mac that means asking for
// "removable media", not "external": the built-in SD reader calls itself
// internal, and a listing of external disks misses the card in it. And the
// disk the computer runs from is never offered, removable or not: a Mac or a
// PC can start from a USB drive, a Linux live stick is removable media.
//
// What is on a card decides what the installer offers. A card with ZyperOS's
// own system on it is known by its boot partition: PX2BOOT on the GKD Pixel
// 2's, BRICKBOOT on the Brick's, each device's own (DEVICES). Its games partition is ZYPEROS, made by its
// first start (TORTOS on a card from before ZyperOS, which updates in place).
// ZyperOS/VERSION there says which ZyperOS (TortOS/VERSION, which TortOS).
//
// A handheld's Flash Drive is removable media too, and it is no card: the
// handheld shares one partition of its card, ZYPEROS, as a disk of its own,
// with no partition table and no system around it. A card image written
// there lands inside ZYPEROS, and the card no longer starts. It is known by
// what the drive itself says it is (FLASH_DRIVE_VENDOR), listed so the page
// can say what it is, and never chosen or written.

use serde::Serialize;
use std::fs;
use std::path::Path;

/// What the installer knows of one handheld. A row in DEVICES is all a new
/// handheld needs here: nothing else in the installer names a device. Its
/// facts are its own in ZyperOS (a test holds each row to them): `name` and
/// `boot_label` its profile's (src/device/<id>_profile.c), `boot_loader_at`
/// its card layout's (plastron's board/<board>/genimage.cfg), `closed` and
/// `ports` its image's build (plastron's configs/<board>_defconfig,
/// config/device/<id>.mk). The page's own copy of the words is app.js's
/// DEVICES, held to this table by a test too.
#[derive(Debug)]
pub struct Spec {
    /// Its id, as ZyperOS names it (config/devices, the release's
    /// ZyperOS-v<version>-<id>.img.xz, the page's data-value)
    pub id: &'static str,
    /// Its name, as its profile and the page say it
    pub name: &'static str,
    /// Its name in a sentence: "This card is for the R36S."
    pub the: &'static str,
    /// Its boot partition's FAT label, which says a card or an image is its
    pub boot_label: &'static str,
    /// The variable that names a card image to use instead of downloading
    /// one, for trying a build before it is published: its device is offered
    /// even when the release has no image for it
    pub image_var: &'static str,
    /// Where its card's boot loader starts, in bytes (the u-boot partition's
    /// offset in its image's genimage.cfg): an update writes from there
    /// through the root, and the table before it is the card's own and
    /// stays (install.rs): 32 KiB on the Pixel 2's layout (MBR), 128 KiB on
    /// the Brick's (GPT)
    pub boot_loader_at: u64,
    /// Its images list closed files its card needs, in their system
    /// (closed.rs): a package of its image's build writes a list in
    /// /usr/share/zyperos/closed. For such a card the installer reads the
    /// image's own lists and puts exactly the files they name in closed/ on
    /// the boot partition; for any other, it reads nothing more of the image
    pub closed: bool,
    /// The boards picked on the page, each with the panel its card drives
    /// (r36s.rs); empty where a card is the same for every board
    pub boards: &'static [crate::r36s::Board],
    /// The screen panels its units come with, picked on the page, and the
    /// file at its boot partition's top whose zy_panel= line picks one
    /// (panels.rs); None where the card drives the one panel every unit has
    pub panels: Option<&'static crate::panels::Panels>,
    /// Its system runs PortMaster's ports ("ports" in its build's
    /// ZYDEV_HELPERS, config/device/<id>.mk): the page offers PortMaster for
    /// use without Wi-Fi for its cards (portmaster.rs), and only for them
    pub ports: bool,
    /// The handheld whose card image carries it, on that one's system with
    /// a board of its own (config/handhelds: "id image"), "" for one with an
    /// image of its own: the TrimUI Brick Pro's is the Brick's, the Powkiddy
    /// RGB20S's the R36S's. Its card is that image with its lines (carried.rs:
    /// a line naming it, or its own board's on an image whose boards are
    /// picked), and its boot label, build and image file that handheld's
    pub carried_by: &'static str,
}

/// Every handheld this installer knows, in the order the page shows them.
/// A test handheld is here too: the page offers it as In testing, and its
/// card is written only from an image file that is for it, until a release
/// carries its image (config/devices).
pub static DEVICES: [Spec; 9] = [
    Spec {
        id: "pixel2",
        name: "GKD Pixel 2",
        the: "the GKD Pixel 2",
        boot_label: "PX2BOOT",
        // The first device, before there were others to tell apart
        image_var: "ZYPEROS_IMAGE",
        boot_loader_at: 32 * 1024,
        closed: false,
        boards: &[],
        panels: None,
        ports: true,
        carried_by: "",
    },
    Spec {
        id: "brick",
        name: "TrimUI Brick",
        the: "the TrimUI Brick",
        boot_label: "BRICKBOOT",
        image_var: "ZYPEROS_BRICK_IMAGE",
        boot_loader_at: 128 * 1024,
        closed: true,
        boards: &[],
        panels: None,
        ports: true,
        carried_by: "",
    },
    // The TrimUI Smart Pro runs the Brick's system: its card is the Brick's
    // layout, with the same closed files, and it runs ports as the Brick does
    Spec {
        id: "smartpro",
        name: "TrimUI Smart Pro",
        the: "the TrimUI Smart Pro",
        boot_label: "SMARTBOOT",
        image_var: "ZYPEROS_SMARTPRO_IMAGE",
        boot_loader_at: 128 * 1024,
        closed: true,
        boards: &[],
        panels: None,
        ports: true,
        carried_by: "",
    },
    // The R36S, on the Pixel 2's system and card layout with its own boot
    // partition (plastron's board/r36s). Its board's panel is picked on the
    // page (r36s.rs), and it runs ports as the Pixel 2 does
    Spec {
        id: "r36s",
        name: "R36S",
        the: "the R36S",
        boot_label: "R36SBOOT",
        image_var: "ZYPEROS_R36S_IMAGE",
        boot_loader_at: 32 * 1024,
        closed: false,
        boards: &crate::r36s::BOARDS,
        panels: None,
        ports: true,
        carried_by: "",
    },
    // The TrimUI Brick Pro (TG4040), on the Brick's image with a board of its
    // own: its card is the Brick's, with brick-boot.txt naming it
    // (carried.rs). Only the TG4040: TrimUI's TG4070, the Brick Pro U, is
    // another chip in the same body, which ZyperOS doesn't run on
    Spec {
        id: "brickpro",
        name: "TrimUI Brick Pro",
        the: "the TrimUI Brick Pro",
        boot_label: "BRICKBOOT",
        image_var: "ZYPEROS_BRICK_IMAGE",
        boot_loader_at: 128 * 1024,
        closed: true,
        boards: &[],
        panels: None,
        ports: true,
        carried_by: "brick",
    },
    // The BatleXP G350, on the RK3326 card layout with its own boot partition
    // (plastron's board/g350) and PortMaster support. Its units come with one
    // of two panels, picked on the page (panels.rs)
    Spec {
        id: "g350",
        name: "BatleXP G350",
        the: "the BatleXP G350",
        boot_label: "G350BOOT",
        image_var: "ZYPEROS_G350_IMAGE",
        boot_loader_at: 32 * 1024,
        closed: false,
        boards: &[],
        panels: Some(&crate::panels::G350),
        ports: true,
        carried_by: "",
    },
    // The TrimUI Smart Pro S (TrimUI's TG5050, Allwinner A523): an image of
    // its own (plastron's board/smartpros) on the Brick's card layout, so the
    // Brick's update, closed files of its own: ARM's Mali-G57 library
    // (plastron's package/mali-g57, its list in the image), and ports, which
    // its system runs on that library
    Spec {
        id: "smartpros",
        name: "TrimUI Smart Pro S",
        the: "the TrimUI Smart Pro S",
        boot_label: "SMARTSBOOT",
        image_var: "ZYPEROS_SMARTPROS_IMAGE",
        boot_loader_at: 128 * 1024,
        closed: true,
        boards: &[],
        panels: None,
        ports: true,
        carried_by: "",
    },
    // The Powkiddy RGB20S, on the R36S's image with a board of its own: its
    // card is the R36S's, with its board's lines in r36s-boot.txt (its panel
    // and its motor, carried.rs), so no Board step for it
    Spec {
        id: "rgb20s",
        name: "Powkiddy RGB20S",
        the: "the Powkiddy RGB20S",
        boot_label: "R36SBOOT",
        image_var: "ZYPEROS_R36S_IMAGE",
        boot_loader_at: 32 * 1024,
        closed: false,
        boards: &[],
        panels: None,
        ports: true,
        carried_by: "r36s",
    },
    // The Anbernic RG35XX SP (Allwinner H700): an image of its own
    // (plastron's board/rg35xxsp) on an MBR card whose boot loader starts at
    // 8 KiB, where the H700's boot ROM reads it; no closed files and no
    // ports. Its units come with one of two panels, picked on the page
    // (panels.rs)
    Spec {
        id: "rg35xxsp",
        name: "Anbernic RG35XX SP",
        the: "the Anbernic RG35XX SP",
        boot_label: "RG35XXSP",
        image_var: "ZYPEROS_RG35XXSP_IMAGE",
        boot_loader_at: 8 * 1024,
        closed: false,
        boards: &[],
        panels: Some(&crate::panels::RG35XXSP),
        ports: false,
        carried_by: "",
    },
];

/// What the page sends for an update with no board or panel picked: the
/// write reads the card's own boot file on the card itself (cardfile.rs) and
/// keeps its board's lines (r36s.rs's keep_into_boot) or its panel
/// (panels.rs), whether or not this computer mounted its boot partition
pub const KEEP: &str = "keep";

/// The row of a device's Board step its card's own boot file picks, on its
/// boot partition mounted at `root`: its panel (panels.rs), or its board by
/// the id the file names (r36s.rs). None for a device with neither, and for
/// a file that names none
fn board_on(root: &Path, d: Device) -> Option<String> {
    if d.spec().panels.is_some() {
        crate::panels::on_card(root, d)
    } else if !d.spec().boards.is_empty() {
        crate::r36s::on_card(root)
    } else {
        None
    }
}

/// A handheld this installer knows: a row of DEVICES. The page gets its id.
#[derive(Clone, Copy)]
pub struct Device(&'static Spec);

impl PartialEq for Device {
    fn eq(&self, other: &Self) -> bool {
        self.0.id == other.0.id
    }
}

impl Eq for Device {}

impl std::fmt::Debug for Device {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str(self.0.id)
    }
}

impl Serialize for Device {
    fn serialize<S: serde::Serializer>(&self, s: S) -> Result<S::Ok, S::Error> {
        s.serialize_str(self.0.id)
    }
}

impl Device {
    /// Every device this installer knows, in the order the page shows them
    pub fn all() -> impl Iterator<Item = Device> {
        DEVICES.iter().map(Device)
    }

    /// Its facts (Spec)
    pub fn spec(self) -> &'static Spec {
        self.0
    }

    /// Its id, as ZyperOS names it (Spec::id)
    pub fn id(self) -> &'static str {
        self.0.id
    }

    /// The handheld whose card image it is written with: its own, or the
    /// one that carries it (Spec::carried_by)
    pub fn image(self) -> Device {
        Device::from_id(self.0.carried_by).unwrap_or(self)
    }

    /// Whether another's image carries it (Spec::carried_by)
    pub fn carried(self) -> bool {
        self.image() != self
    }

    pub fn from_id(id: &str) -> Option<Device> {
        Device::all().find(|d| d.id() == id)
    }
}

/// A device by its id, for the tests
#[cfg(test)]
pub fn dev(id: &str) -> Device {
    Device::from_id(id).unwrap_or_else(|| panic!("no device {id}"))
}

/// The installers' shared data, as the Android app reads it from its assets:
/// tools/installer-data.py writes it from this repository's sources, these
/// tables among them, and each module's tests hold its part to its own
/// tables, so the two installers cannot drift
#[cfg(test)]
pub(crate) fn installer_data() -> serde_json::Value {
    serde_json::from_str(include_str!("../../../android/app/src/main/assets/installer-data.json"))
        .expect("installer-data.json is JSON")
}

#[derive(Serialize, Clone, Debug)]
pub struct Card {
    /// How this system names the disk: disk4 on a Mac, /dev/sdb on Linux,
    /// \\.\PhysicalDrive2 on Windows
    pub id: String,
    /// The volume's label where there is one, else the reader's name
    pub name: String,
    pub size_bytes: u64,
    /// The reader or drive, as the system names it
    pub reader: String,
    /// Which device's system is on it, if any
    pub device: Option<Device>,
    /// "ZyperOS", or "TortOS" for a card from before ZyperOS: whose folder
    /// the games partition has. None until the games partition can be read
    pub os: Option<String>,
    /// The version from ZyperOS/VERSION (or TortOS/VERSION)
    pub version: Option<String>,
    pub games: u32,
    pub songs: u32,
    pub books: u32,
    /// Where its games partition is mounted, if it is
    pub volume: Option<String>,
    /// Read-only media: an SD card with its lock switch down
    pub locked: bool,
    /// A ZyperOS handheld's Flash Drive (FLASH_DRIVE_VENDOR): only the
    /// ZYPEROS partition of the card in it, not the card. Shown, never
    /// chosen, never written (writable)
    pub flash_drive: bool,
    /// A disk that looks fixed (Linux): a USB one that says its medium doesn't
    /// come out, or one that says it does on a hard drive's own bus. A hard
    /// drive or an SSD, or a card in a reader that looks like one. Nothing
    /// tells the two apart, so it is listed for the page to say why, never
    /// read, mounted, chosen or written
    pub fixed: bool,
    /// False for a card with ZyperOS's own system that has never been
    /// started: its games partition is made by its first start, and until
    /// then there is no ZyperOS/ and no version to read
    pub started: bool,
    /// The player's PICO-8 in Bios/PICO-8 on its games partition: its
    /// version, "" when its version.txt doesn't say (put there by hand), None
    /// when there is none (pico8.rs)
    pub pico8: Option<String>,
    /// PortMaster's own full installer in Roms/Ports/PortMaster-offline on
    /// its games partition, for an install with no Wi-Fi (portmaster.rs)
    pub portmaster: bool,
    /// On a Flash Drive: what the handheld says of itself in its note at
    /// the drive's root (drive.rs), for Update over Flash Drive. None
    /// before a ZyperOS that writes it, and on every card
    pub handheld: Option<crate::drive::Handheld>,
    /// The row of its Board step its boot partition's own file picks, by
    /// the page's value for it (board_on): its screen panel, or the R36S's
    /// board its file names. The page's update starts on it; the write keeps
    /// what the card has whether or not this is known (KEEP). None when the
    /// file names none, and while the boot partition isn't mounted
    pub board: Option<String>,
}

/// A Flash Drive mounted at `root`: its volume, and the handheld's note on it
fn read_flash_drive(card: &mut Card, root: &str) {
    card.volume = Some(root.to_string());
    card.handheld = crate::drive::read(Path::new(root));
}

/// The device whose system a boot partition's label names (Spec::boot_label):
/// PX2BOOT the GKD Pixel 2's, BRICKBOOT the Brick's, and so on; a handheld
/// another's image carries has that one's label, which names that one. None
/// for any other label.
pub fn system_of(label: &str) -> Option<Device> {
    Device::all().find(|d| !d.carried() && d.0.boot_label == label)
}

/// The games partition's label: ZYPEROS, or TORTOS on a card made before
/// ZyperOS
fn is_games(label: &str) -> bool {
    matches!(label, "ZYPEROS" | "TORTOS")
}

/// The vendor a ZyperOS handheld's Flash Drive gives the computer in its
/// SCSI inquiry (plastron's package/usbdrive/src/inquiry.h, held to this by
/// a test): ZyperOS on every handheld, and in every ZyperOS that has Flash
/// Drive, the ones that named the drive "ZyperOS <handheld> card" included.
/// No card reader and no flash drive says it. By the drive's own word, not
/// by what is on it: a card in a reader has ZYPEROS too, and a flash drive
/// formatted with no partition table is a disk like this one.
pub const FLASH_DRIVE_VENDOR: &str = "ZyperOS";

/// Whether a disk's vendor, as the system read it from the drive, is a
/// ZyperOS handheld's Flash Drive's. SCSI pads it with spaces to 8
/// characters, and a system may pass them on.
fn flash_drive_vendor(vendor: &str) -> bool {
    vendor.trim() == FLASH_DRIVE_VENDOR
}

/// What the page says of a handheld's Flash Drive (app.js's FLASH_DRIVE,
/// held to this by a test)
pub const FLASH_DRIVE: &str =
    "A handheld's Flash Drive: only the ZYPEROS part of its card. To install or update, put the card in a card reader.";

const AUDIO: &[&str] = &["mp3", "m4a", "m4b", "aac", "flac", "ogg", "opus", "wav"];

fn visible(name: &str) -> bool {
    !name.starts_with('.')
}

fn entries(dir: &Path) -> Vec<fs::DirEntry> {
    fs::read_dir(dir)
        .map(|it| {
            it.flatten()
                .filter(|e| visible(&e.file_name().to_string_lossy()))
                .collect()
        })
        .unwrap_or_default()
}

/// Games: each file or folder in a console's folder under Roms/, as a game
/// with several discs keeps them in a folder of its own.
fn count_games(root: &Path) -> u32 {
    entries(&root.join("Roms"))
        .iter()
        .filter(|console| console.path().is_dir())
        .map(|console| entries(&console.path()).len() as u32)
        .sum()
}

/// Songs: every audio file anywhere under Music/.
fn count_songs(dir: &Path) -> u32 {
    entries(dir)
        .iter()
        .map(|e| {
            let p = e.path();
            if p.is_dir() {
                count_songs(&p)
            } else {
                let ext = p.extension().map(|x| x.to_string_lossy().to_lowercase());
                u32::from(ext.is_some_and(|x| AUDIO.contains(&x.as_str())))
            }
        })
        .sum()
}

/// Audiobooks: each folder or audio file straight in Audiobooks/ is one book,
/// however many chapter files it holds.
fn count_books(root: &Path) -> u32 {
    entries(&root.join("Audiobooks"))
        .iter()
        .filter(|e| {
            let p = e.path();
            p.is_dir()
                || p.extension()
                    .map(|x| x.to_string_lossy().to_lowercase())
                    .is_some_and(|x| AUDIO.contains(&x.as_str()))
        })
        .count() as u32
}

fn read_version(folder: &Path) -> Option<String> {
    let v = fs::read_to_string(folder.join("VERSION")).ok()?;
    let v = v.trim();
    (!v.is_empty()).then(|| v.to_string())
}

/// Fills in what a mounted volume holds. `system` is the device whose boot
/// partition the disk carries, if any (system_of).
fn read_contents(card: &mut Card, root: &Path, system: Option<Device>) {
    card.volume = Some(root.to_string_lossy().into_owned());
    card.device = system;
    for os in ["ZyperOS", "TortOS"] {
        let folder = root.join(os);
        if system.is_some() && folder.is_dir() {
            card.os = Some(os.to_string());
            card.version = read_version(&folder);
            break;
        }
    }
    card.games = count_games(root);
    card.songs = count_songs(&root.join("Music"));
    card.books = count_books(root);
    card.pico8 = system.and_then(|_| crate::pico8::on_card(root));
    card.portmaster = system.is_some_and(|d| d.spec().ports) && crate::portmaster::on_card(root);
}

#[cfg(target_os = "macos")]
mod system {
    use super::*;
    use plist::Value;
    use std::process::Command;

    fn diskutil(args: &[&str]) -> Option<Value> {
        let out = Command::new("diskutil").args(args).output().ok()?;
        if !out.status.success() {
            return None;
        }
        Value::from_reader_xml(&out.stdout[..]).ok()
    }

    fn text(d: &plist::Dictionary, key: &str) -> String {
        d.get(key).and_then(Value::as_string).unwrap_or("").to_string()
    }

    fn flag(d: &plist::Dictionary, key: &str) -> bool {
        d.get(key).and_then(Value::as_boolean).unwrap_or(false)
    }

    /// The whole disk a disk or partition identifier is on: disk0 for
    /// disk0s2
    pub(crate) fn whole(id: &str) -> String {
        let digits = id.strip_prefix("disk").map_or(0, |r| r.bytes().take_while(u8::is_ascii_digit).count());
        id[..("disk".len() + digits).min(id.len())].to_string()
    }

    /// The disks the running system is on: the whole disk under the volume
    /// at /, and for APFS the physical stores of its container, which is how
    /// a Mac started from an external drive names that drive.
    fn system_disks() -> Vec<String> {
        let Some(root) = diskutil(&["info", "-plist", "/"]) else { return Vec::new() };
        let Some(root) = root.as_dictionary() else { return Vec::new() };
        let mut disks = vec![whole(&text(root, "ParentWholeDisk"))];
        for store in root.get("APFSPhysicalStores").and_then(Value::as_array).into_iter().flatten() {
            if let Some(s) = store.as_dictionary() {
                disks.push(whole(&text(s, "APFSPhysicalStore")));
            }
        }
        disks.retain(|d| d.len() > "disk".len());
        disks
    }

    pub fn list() -> Vec<Card> {
        let Some(all) = diskutil(&["list", "-plist"]) else { return Vec::new() };
        // Asked first: without an answer, no disk is offered at all
        let system = system_disks();
        if system.is_empty() {
            return Vec::new();
        }
        let Some(disks) = all
            .as_dictionary()
            .and_then(|d| d.get("AllDisksAndPartitions"))
            .and_then(Value::as_array)
        else {
            return Vec::new();
        };
        let mut cards = Vec::new();
        for disk in disks.iter().filter_map(Value::as_dictionary) {
            let id = text(disk, "DeviceIdentifier");
            if system.contains(&id) {
                continue;
            }
            let Some(info) = diskutil(&["info", "-plist", &id]) else { continue };
            let Some(info) = info.as_dictionary() else { continue };
            cards.extend(card_of(disk, info));
        }
        cards
    }

    /// A ZyperOS handheld's Flash Drive, by the name macOS gives the medium:
    /// "<vendor> <product> Media", which IOBlockStorageDriver::acceptNewMedia
    /// makes from the drive's own inquiry (IOStorageFamily), so "ZyperOS
    /// Games partition Media", and "ZyperOS R36S card Media" from a handheld
    /// that named its drive so
    pub(super) fn flash_drive_media(name: &str) -> bool {
        name.strip_prefix(FLASH_DRIVE_VENDOR).is_some_and(|rest| rest.starts_with(' '))
    }

    /// The card a whole disk is, from its entry in `diskutil list -plist`
    /// and its `diskutil info -plist`; None for a disk that is no card
    pub(super) fn card_of(disk: &plist::Dictionary, info: &plist::Dictionary) -> Option<Card> {
        // A card: removable media, a real device, not a disk image
        if !flag(info, "RemovableMedia")
            || text(info, "VirtualOrPhysical") == "Virtual"
            || text(info, "BusProtocol") == "Disk Image"
        {
            return None;
        }
        let partitions: Vec<&plist::Dictionary> = disk
            .get("Partitions")
            .and_then(Value::as_array)
            .map(|a| a.iter().filter_map(Value::as_dictionary).collect())
            .unwrap_or_default();
        let system = partitions.iter().find_map(|p| system_of(&text(p, "VolumeName")));
        let started = system.is_none() || partitions.iter().any(|p| is_games(&text(p, "VolumeName")));
        let size = info.get("TotalSize").and_then(Value::as_unsigned_integer).unwrap_or(0);
        let mut card = Card {
            id: text(disk, "DeviceIdentifier"),
            name: text(info, "MediaName"),
            size_bytes: size,
            reader: text(info, "MediaName"),
            // An SD card's lock switch, down
            locked: info.get("WritableMedia").and_then(Value::as_boolean) == Some(false),
            flash_drive: false,
            fixed: false,
            device: None,
            os: None,
            version: None,
            games: 0,
            songs: 0,
            books: 0,
            volume: None,
            started,
            pico8: None,
            portmaster: false,
            handheld: None,
            board: None,
        };
        // A handheld's Flash Drive: the whole disk is its ZYPEROS, with no
        // partition table, which macOS mounts as the disk itself. Nothing of
        // a card to read on it
        if flash_drive_media(&text(info, "IORegistryEntryName")) {
            card.flash_drive = true;
            if let Some(name) = Some(text(disk, "VolumeName")).filter(|n| !n.is_empty()) {
                card.name = name;
            }
            if let Some(m) = Some(text(info, "MountPoint")).filter(|m| !m.is_empty()) {
                read_flash_drive(&mut card, &m);
            }
            return Some(card);
        }
        // Where the games are: ZYPEROS on a card with ZyperOS's own system
        // (on a Brick card not started yet the largest is its root), else
        // the largest partition
        let main = if system.is_some() {
            partitions.iter().find(|p| is_games(&text(p, "VolumeName")))
        } else {
            partitions
                .iter()
                .max_by_key(|p| p.get("Size").and_then(Value::as_unsigned_integer).unwrap_or(0))
        };
        if let Some(name) = main.map(|p| text(p, "VolumeName")).filter(|n| !n.is_empty()) {
            card.name = name;
        }
        match main.map(|p| text(p, "MountPoint")).filter(|m| !m.is_empty()) {
            Some(m) => read_contents(&mut card, Path::new(&m), system),
            None => card.device = system,
        }
        // The row its boot partition's own file picks, where it is mounted
        if let Some(d) = system {
            card.board = partitions
                .iter()
                .find(|p| text(p, "VolumeName") == d.spec().boot_label)
                .map(|p| text(p, "MountPoint"))
                .filter(|m| !m.is_empty())
                .and_then(|m| board_on(Path::new(&m), d));
        }
        Some(card)
    }
}

/// Linux: lsblk, which every distribution has, for disks and their
/// partitions' labels and mount points. A card shows as the Pixel 2's or the
/// Brick's from its boot partition's label even before the desktop mounts it;
/// what is on it can only be read once it is mounted. A desktop mounts a
/// card's partitions by itself, or only once one is clicked (Ubuntu 26.04's
/// live session, 2026-10-24): a card's FAT and exFAT partitions not mounted
/// are mounted here, once each time it goes in, through udisks, as the desktop
/// would, without a password, tried again over the next polls while one is
/// still not mounted (right after a card goes in, lsblk can know a partition a
/// moment before udisks does, and the first try fails). The installer reads
/// what is on a card through them, and a move and a restore copy files through
/// them.
#[cfg(target_os = "linux")]
mod system {
    use super::*;
    use serde_json::Value;
    use std::process::Command;

    pub(super) fn lsblk() -> Option<String> {
        let out = Command::new("lsblk")
            .args(["-J", "-b", "-o", "NAME,PATH,SIZE,RM,TRAN,RO,TYPE,VENDOR,MODEL,LABEL,FSTYPE,MOUNTPOINT,MOUNTPOINTS"])
            .output()
            .ok()?;
        out.status.success().then(|| String::from_utf8_lossy(&out.stdout).into_owned())
    }

    /// How many polls have tried to mount a card's partitions since it went
    /// in, up to TRIES: a card taken out comes off it
    static MOUNTED: std::sync::Mutex<Vec<(String, u32)>> = std::sync::Mutex::new(Vec::new());
    const TRIES: u32 = 5;

    pub fn list() -> Vec<Card> {
        let Some(mut json) = lsblk() else { return Vec::new() };
        let cards = parse(&json);
        let mut mounted = MOUNTED.lock().unwrap();
        mounted.retain(|(d, _)| cards.iter().any(|c| &c.id == d));
        let mut tried = Vec::new();
        for (disk, part) in unmounted(&json) {
            let n = mounted.iter().find(|(d, _)| *d == disk).map_or(0, |(_, n)| *n);
            if n >= TRIES {
                continue;
            }
            let _ = Command::new("udisksctl").args(["mount", "-b", &part, "--no-user-interaction"]).output();
            if !tried.contains(&disk) {
                tried.push(disk);
            }
        }
        for disk in &tried {
            match mounted.iter_mut().find(|(d, _)| d == disk) {
                Some((_, n)) => *n += 1,
                None => mounted.push((disk.clone(), 1)),
            }
        }
        let tried = !tried.is_empty();
        if tried {
            json = lsblk().unwrap_or(json);
        }
        parse(&json)
    }

    /// The FAT and exFAT partitions of the cards parse lists that have no
    /// mount point: (the card, the partition)
    pub(super) fn unmounted(json: &str) -> Vec<(String, String)> {
        let Ok(root) = serde_json::from_str::<Value>(json) else { return Vec::new() };
        let ids: Vec<String> = parse(json).into_iter().filter(|c| !c.fixed).map(|c| c.id).collect();
        let mut out = Vec::new();
        for d in root.get("blockdevices").and_then(Value::as_array).into_iter().flatten() {
            let path = text(d, "path");
            if !ids.iter().any(|i| i == path) {
                continue;
            }
            for p in d.get("children").and_then(Value::as_array).into_iter().flatten() {
                if text(p, "mountpoint").is_empty() && matches!(text(p, "fstype"), "vfat" | "exfat") {
                    out.push((path.to_string(), text(p, "path").to_string()));
                }
            }
        }
        out
    }

    // lsblk's JSON changed over the years: flags and sizes were strings
    // ("1", "64021856256") before util-linux 2.33 and are true and numbers since
    fn truthy(v: Option<&Value>) -> bool {
        match v {
            Some(Value::Bool(b)) => *b,
            Some(Value::String(s)) => s == "1",
            Some(Value::Number(n)) => n.as_u64() == Some(1),
            _ => false,
        }
    }

    fn number(v: Option<&Value>) -> u64 {
        match v {
            Some(Value::Number(n)) => n.as_u64().unwrap_or(0),
            Some(Value::String(s)) => s.parse().unwrap_or(0),
            _ => 0,
        }
    }

    fn text<'a>(v: &'a Value, key: &str) -> &'a str {
        v.get(key).and_then(Value::as_str).unwrap_or("").trim()
    }

    /// The running system's own disk is never a card: on a Raspberry Pi it is
    /// an SD card too, and a live USB stick's (Ubuntu's, 2026-10-24) is
    /// removable and mounted at /cdrom and under /var. A disk with anything
    /// mounted outside where desktops put removable drives is the system's:
    /// a partition, the whole disk, or what is inside a partition (an
    /// encrypted one, LVM's volumes), which lsblk has as its children.
    fn holds_the_system(d: &Value) -> bool {
        // MOUNTPOINT is one mount of a partition's, MOUNTPOINTS all of them: a
        // system on btrfs can have its root's disk at a folder in /mnt too
        let all = d.get("mountpoints").and_then(Value::as_array).into_iter().flatten().filter_map(Value::as_str);
        all.chain([text(d, "mountpoint")]).any(|m| {
            !m.is_empty() && m != "/mnt" && !["/media/", "/run/media/", "/mnt/"].iter().any(|r| m.starts_with(r))
        }) || d.get("children").and_then(Value::as_array).into_iter().flatten().any(holds_the_system)
    }

    /// An SD card in a slot of the computer's own. The other mmcblk disks are
    /// eMMC, soldered in: a fixed disk, and often the system's
    fn is_sd(name: &str) -> bool {
        fs::read_to_string(format!("/sys/block/{name}/device/type")).is_ok_and(|t| t.trim() == "SD")
    }

    pub(super) fn parse(json: &str) -> Vec<Card> {
        cards_in(json, &is_sd)
    }

    /// The cards in lsblk's JSON, by what each disk says of itself: RM, its
    /// medium comes out (a card in a reader, a flash drive), or an SD card in
    /// the computer's own slot, which has no RM. Not by HOTPLUG: that is the
    /// USB port's word, and a backup drive is on a USB port too. Nor by RM on
    /// a hard drive's own bus: some kernels give it to an internal disk on a
    /// SATA port that takes a disk while the computer runs
    pub(super) fn cards_in(json: &str, is_sd: &dyn Fn(&str) -> bool) -> Vec<Card> {
        let Ok(root) = serde_json::from_str::<Value>(json) else { return Vec::new() };
        let Some(devices) = root.get("blockdevices").and_then(Value::as_array) else {
            return Vec::new();
        };
        let mut cards = Vec::new();
        for d in devices {
            let name = text(d, "name");
            let (rm, tran) = (truthy(d.get("rm")), text(d, "tran"));
            let internal = matches!(tran, "sata" | "ata" | "sas" | "nvme");
            let removable = (rm && !internal) || (name.starts_with("mmcblk") && is_sd(name));
            let fixed = !removable && (rm || tran == "usb");
            let size = number(d.get("size"));
            if text(d, "type") != "disk" || !(removable || fixed) || size == 0 {
                continue;
            }
            let parts: Vec<Value> = d.get("children").and_then(Value::as_array).cloned().unwrap_or_default();
            if holds_the_system(d) {
                continue;
            }
            let system = parts.iter().find_map(|p| system_of(text(p, "label")));
            let started = system.is_none() || parts.iter().any(|p| is_games(text(p, "label")));
            let model = text(d, "model");
            let mut card = Card {
                id: text(d, "path").to_string(),
                name: if model.is_empty() { name.to_string() } else { model.to_string() },
                size_bytes: size,
                reader: model.to_string(),
                locked: truthy(d.get("ro")),
                flash_drive: false,
                fixed: false,
                device: None,
                os: None,
                version: None,
                games: 0,
                songs: 0,
                books: 0,
                volume: None,
                started,
                pico8: None,
                portmaster: false,
                handheld: None,
                board: None,
            };
            // A handheld's Flash Drive, by its vendor (lsblk's VENDOR, the
            // drive's inquiry as the kernel keeps it in the disk's
            // device/vendor): the whole disk is its ZYPEROS, with no partition
            // table. Nothing of a card to read on it
            if flash_drive_vendor(text(d, "vendor")) {
                card.flash_drive = true;
                if let Some(l) = Some(text(d, "label")).filter(|l| !l.is_empty()) {
                    card.name = l.to_string();
                }
                if let Some(m) = Some(text(d, "mountpoint")).filter(|m| !m.is_empty()) {
                    read_flash_drive(&mut card, m);
                }
                cards.push(card);
                continue;
            }
            if fixed {
                card.fixed = true;
                cards.push(card);
                continue;
            }
            // Where the games are: ZYPEROS on a card with ZyperOS's own system,
            // never its root, which a desktop may mount too (and whose label,
            // rootfs, once named the card); else the largest partition
            let main = if system.is_some() {
                parts.iter().find(|p| is_games(text(p, "label")))
            } else {
                parts.iter().max_by_key(|p| number(p.get("size")))
            };
            if let Some(l) = main.map(|p| text(p, "label")).filter(|l| !l.is_empty()) {
                card.name = l.to_string();
            }
            match main.map(|p| text(p, "mountpoint")).filter(|m| !m.is_empty()) {
                Some(m) => read_contents(&mut card, Path::new(m), system),
                None => card.device = system,
            }
            // The row its boot partition's own file picks, where it is mounted
            if let Some(d) = system {
                card.board = parts
                    .iter()
                    .find(|p| text(p, "label") == d.spec().boot_label)
                    .map(|p| text(p, "mountpoint"))
                    .filter(|m| !m.is_empty())
                    .and_then(|m| board_on(Path::new(m), d));
            }
            cards.push(card);
        }
        cards
    }
}

/// Windows: the disks whose media is removable (a card in a reader; never a
/// hard drive, internal or external), each with the drive letters on it, so a
/// card with ZyperOS's own system (PX2BOOT or BRICKBOOT, and ZYPEROS) shows once.
/// The disk Windows runs from is never offered, removable or not (Windows To
/// Go, a PC started from a USB drive).
/// By disk, not by letter: Windows doesn't always mount a card's partitions
/// (seen 2026-10-24, on a machine where it had before), and a blank card, or
/// one an interrupted install left without a table, has no readable volume at
/// all. Either way the card is still listed. A card whose data partitions have
/// no letters gets them, tried over the first polls after it goes in, as
/// Windows would have given them: the installer reads what is on a card through its letters.
#[cfg(windows)]
mod system {
    use super::*;
    use std::collections::BTreeMap;
    use windows::core::PCWSTR;
    use windows::Win32::Foundation::{CloseHandle, HANDLE};
    use windows::Win32::Storage::FileSystem::{
        CreateFileW, GetLogicalDrives, GetVolumeInformationW, FILE_FLAGS_AND_ATTRIBUTES,
        FILE_SHARE_READ, FILE_SHARE_WRITE, OPEN_EXISTING,
    };
    use windows::Win32::System::Ioctl::{IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, IOCTL_STORAGE_GET_DEVICE_NUMBER};
    use windows::Win32::System::IO::DeviceIoControl;

    /// CTL_CODE(IOCTL_STORAGE_BASE 0x2d, 0x500, METHOD_BUFFERED,
    /// FILE_ANY_ACCESS): winioctl.h's value
    const IOCTL_STORAGE_QUERY_PROPERTY: u32 = 0x002D_1400;

    fn wide(s: &str) -> Vec<u16> {
        s.encode_utf16().chain(Some(0)).collect()
    }

    /// Opened with no access at all: enough to ask questions, never to write.
    fn open(path: &str) -> Option<HANDLE> {
        let w = wide(path);
        unsafe {
            CreateFileW(PCWSTR(w.as_ptr()), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, None, OPEN_EXISTING,
                        FILE_FLAGS_AND_ATTRIBUTES(0), None)
        }
        .ok()
    }

    fn disk_number(letter: char) -> Option<u32> {
        let h = open(&format!("\\\\.\\{letter}:"))?;
        // STORAGE_DEVICE_NUMBER: type, number, partition
        let mut out = [0u32; 3];
        let mut n = 0u32;
        let ok = unsafe {
            DeviceIoControl(h, IOCTL_STORAGE_GET_DEVICE_NUMBER, None, 0, Some(out.as_mut_ptr() as *mut _),
                            std::mem::size_of_val(&out) as u32, Some(&mut n), None)
        }
        .is_ok();
        unsafe { let _ = CloseHandle(h); }
        ok.then_some(out[1])
    }

    /// The disk's size, 0 when there is no medium. The geometry request, as
    /// it needs no access to the disk: asking for its length needs read
    /// access, which takes an administrator, and quietly gave 0 without one
    /// (2026-10-07). An empty slot in a reader refuses it, or says 0.
    fn disk_size(disk: u32) -> u64 {
        let Some(h) = open(&format!("\\\\.\\PhysicalDrive{disk}")) else { return 0 };
        // DISK_GEOMETRY_EX: a 24-byte DISK_GEOMETRY, then the size; u64s for
        // the alignment, and room for the partition and detection data after
        let mut out = [0u64; 32];
        let mut n = 0u32;
        let ok = unsafe {
            DeviceIoControl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, None, 0, Some(out.as_mut_ptr() as *mut _),
                            std::mem::size_of_val(&out) as u32, Some(&mut n), None)
        }
        .is_ok();
        unsafe { let _ = CloseHandle(h); }
        if ok && n >= 32 { out[3] } else { 0 }
    }

    /// The volume's label, or None when there is no volume to read: an empty
    /// card reader slot.
    fn label(letter: char) -> Option<String> {
        let root = wide(&format!("{letter}:\\"));
        let mut name = [0u16; 261];
        unsafe { GetVolumeInformationW(PCWSTR(root.as_ptr()), Some(&mut name), None, None, None, None) }.ok()?;
        let len = name.iter().position(|&c| c == 0).unwrap_or(name.len());
        Some(String::from_utf16_lossy(&name[..len]))
    }

    /// What the disk says of itself (Described): STORAGE_DEVICE_DESCRIPTOR,
    /// asked with no access to the disk
    fn describe(disk: u32) -> Option<Described> {
        let h = open(&format!("\\\\.\\PhysicalDrive{disk}"))?;
        // STORAGE_PROPERTY_QUERY: StorageDeviceProperty, PropertyStandardQuery
        let query = [0u8; 12];
        let mut out = [0u8; 1024];
        let mut n = 0u32;
        let ok = unsafe {
            DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, Some(query.as_ptr().cast()), 12,
                            Some(out.as_mut_ptr().cast()), out.len() as u32, Some(&mut n), None)
        }
        .is_ok();
        unsafe { let _ = CloseHandle(h); }
        if !ok {
            return None;
        }
        described(&out[..(n as usize).min(out.len())])
    }

    /// How many polls have given letters to a disk's partitions since its card
    /// went in, up to TRIES: a disk with no card, or gone, comes off it
    static MOUNTED: std::sync::Mutex<Vec<(u32, u32)>> = std::sync::Mutex::new(Vec::new());
    const TRIES: u32 = 3;

    /// Letters for the card's data partitions that have none, through
    /// Windows' own storage commands (what Disk Management does): FAT and
    /// exFAT ones, never the Linux system partitions.
    fn mount_unlettered(disk: u32) {
        use std::os::windows::process::CommandExt;
        const CREATE_NO_WINDOW: u32 = 0x0800_0000;
        let script = format!(
            "Get-Partition -DiskNumber {disk} | Where-Object {{ -not $_.DriveLetter -and \
             $_.Type -match 'Basic|IFS|FAT' }} | Add-PartitionAccessPath -AssignDriveLetter"
        );
        let _ = std::process::Command::new("powershell")
            .args(["-NoProfile", "-NonInteractive", "-Command", &script])
            .creation_flags(CREATE_NO_WINDOW)
            .output();
    }

    /// Every drive letter, by the disk it is on, with its label: None for a
    /// letter with no readable volume behind it (an unformatted card)
    fn letters() -> BTreeMap<u32, Vec<(char, Option<String>)>> {
        let bits = unsafe { GetLogicalDrives() };
        let mut disks: BTreeMap<u32, Vec<(char, Option<String>)>> = BTreeMap::new();
        for i in 0..26u8 {
            if bits & (1 << i) == 0 {
                continue;
            }
            let letter = (b'A' + i) as char;
            if let Some(disk) = disk_number(letter) {
                disks.entry(disk).or_default().push((letter, label(letter)));
            }
        }
        disks
    }

    /// The disk Windows runs from: the one under %SystemDrive% (C:), and
    /// under the Windows folder's drive if that is another
    fn system_disks() -> Vec<u32> {
        let mut letters: Vec<char> = Vec::new();
        for var in ["SystemDrive", "windir"] {
            if let Some(c) = std::env::var(var).ok().and_then(|v| v.chars().next()) {
                letters.push(c.to_ascii_uppercase());
            }
        }
        if letters.is_empty() {
            letters.push('C');
        }
        letters.into_iter().filter_map(disk_number).collect()
    }

    pub fn list() -> Vec<Card> {
        let mut letters = letters();
        let system_disks = system_disks();
        let mut mounted = MOUNTED.lock().unwrap();
        let mut cards = Vec::new();
        for disk in 0..32u32 {
            if system_disks.contains(&disk) {
                continue;
            }
            let Some(Described { removable, vendor, product }) = describe(disk) else {
                mounted.retain(|&(d, _)| d != disk);
                continue;
            };
            // A handheld's Flash Drive, by its vendor: the whole disk is its
            // ZYPEROS, with no partition table. Nothing of a card to read on
            // it, and no letters to give it here
            let flash_drive = flash_drive_vendor(&vendor);
            // An empty slot in a reader answers, but has no size: no card
            let size = disk_size(disk);
            if !removable || size == 0 {
                mounted.retain(|&(d, _)| d != disk);
                continue;
            }
            // Tried again over the next polls while it has no readable letter:
            // right after a card goes in, Windows may not have its partitions
            // ready for the first try
            let named: Vec<&str> =
                letters.get(&disk).into_iter().flatten().filter_map(|(_, l)| l.as_deref()).collect();
            let games_missing = named.iter().any(|l| system_of(l).is_some()) && !named.iter().any(|l| is_games(l));
            let n = mounted.iter().find(|(d, _)| *d == disk).map_or(0, |(_, n)| *n);
            if !flash_drive && (named.is_empty() || games_missing) && n < TRIES {
                mount_unlettered(disk);
                letters = self::letters();
                match mounted.iter_mut().find(|(d, _)| *d == disk) {
                    Some((_, n)) => *n += 1,
                    None => mounted.push((disk, 1)),
                }
            }
            let volumes: Vec<(char, String)> = letters
                .get(&disk)
                .map(|v| v.iter().filter_map(|(l, name)| Some((*l, name.clone()?))).collect())
                .unwrap_or_default();
            let system = volumes.iter().find_map(|(_, l)| system_of(l));
            let started = system.is_none() || volumes.iter().any(|(_, l)| is_games(l));
            let games = volumes.iter().find(|(_, l)| system.is_none() || is_games(l)).cloned();
            let reader = if product.is_empty() { format!("Removable drive {disk}") } else { product };
            let mut card = Card {
                id: format!("\\\\.\\PhysicalDrive{disk}"),
                name: reader.clone(),
                size_bytes: size,
                reader,
                locked: false,
                flash_drive,
                fixed: false,
                device: None,
                os: None,
                version: None,
                games: 0,
                songs: 0,
                books: 0,
                volume: None,
                started,
                pico8: None,
                portmaster: false,
                handheld: None,
                board: None,
            };
            if flash_drive {
                if let Some((_, l)) = volumes.iter().find(|(_, l)| !l.is_empty()) {
                    card.name = l.clone();
                }
                if let Some((letter, _)) = volumes.first() {
                    read_flash_drive(&mut card, &format!("{letter}:\\"));
                }
                cards.push(card);
                continue;
            }
            match games {
                Some((letter, l)) => {
                    card.name = if l.is_empty() { format!("{letter}:") } else { l };
                    read_contents(&mut card, Path::new(&format!("{letter}:\\")), system);
                }
                // Not started yet, or nothing readable on it: what its boot
                // partition says, if anything
                None => card.device = system,
            }
            // The row its boot partition's own file picks, where it has a letter
            if let Some(d) = system {
                card.board = volumes
                    .iter()
                    .find(|(_, l)| l == d.spec().boot_label)
                    .and_then(|(letter, _)| board_on(Path::new(&format!("{letter}:\\")), d));
            }
            cards.push(card);
        }
        cards
    }
}

/// What a disk says of itself on Windows, from STORAGE_DEVICE_DESCRIPTOR:
/// whether its media is removable (a card reader says so; a USB hard drive
/// doesn't), and its vendor and product as the drive gave them in its
/// inquiry, for a card the reader's
#[cfg_attr(not(windows), allow(dead_code))]
#[derive(Debug, PartialEq)]
struct Described {
    removable: bool,
    vendor: String,
    product: String,
}

/// STORAGE_DEVICE_DESCRIPTOR's bytes as Windows returns them: RemovableMedia
/// at byte 10, the offsets of the vendor's and the product's strings at 12
/// and 16 (0 for none), each ended by a zero, within the 36-byte head and
/// what follows it. None when it is too short to be one.
#[cfg_attr(not(windows), allow(dead_code))]
fn described(out: &[u8]) -> Option<Described> {
    if out.len() < 36 {
        return None;
    }
    let string = |offset_at: usize| -> String {
        let at = u32::from_le_bytes(out[offset_at..offset_at + 4].try_into().unwrap()) as usize;
        match out.get(at..) {
            Some(rest) if at > 0 => {
                let end = rest.iter().position(|&b| b == 0).unwrap_or(rest.len());
                String::from_utf8_lossy(&rest[..end]).trim().to_string()
            }
            _ => String::new(),
        }
    };
    Some(Described { removable: out[10] != 0, vendor: string(12), product: string(16) })
}

pub fn list() -> Vec<Card> {
    system::list()
}

/// Whether `id` is a card of `size` bytes this computer has now, one that can
/// be written: asked again right before a disk is opened for writing, so
/// nothing but a card from the list, the one the player confirmed, is ever
/// written, and never a handheld's Flash Drive. On Linux this runs in the
/// helper, as root: lsblk alone, mounting nothing. Else why not.
pub fn writable(id: &str, size: u64) -> Result<(), String> {
    #[cfg(target_os = "linux")]
    let cards = system::lsblk().map(|json| system::parse(&json)).unwrap_or_default();
    #[cfg(not(target_os = "linux"))]
    let cards = list();
    writable_in(&cards, id, size)
}

/// writable, of the cards listed
fn writable_in(cards: &[Card], id: &str, size: u64) -> Result<(), String> {
    match cards.iter().find(|c| c.id == id && c.size_bytes == size) {
        Some(c) if c.flash_drive => Err(flash_drive_refused()),
        Some(c) if c.fixed => Err(FIXED_REFUSED.into()),
        Some(c) if !c.locked => Ok(()),
        _ => Err("That card isn't there anymore, or it changed. Choose it again.".into()),
    }
}

/// What a write asked of a fixed disk says
pub const FIXED_REFUSED: &str = "This looks like a fixed disk, as a hard drive is. Put the card in another card reader. Nothing was written.";

/// What a write asked of a handheld's Flash Drive says
pub fn flash_drive_refused() -> String {
    format!("This is {} Nothing was written.", FLASH_DRIVE.replacen("A handheld's", "a handheld's", 1))
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs::{create_dir_all, write};

    fn card() -> Card {
        Card { id: "t".into(), name: String::new(), size_bytes: 0, reader: String::new(), locked: false,
               flash_drive: false, fixed: false, device: None, os: None, version: None, games: 0, songs: 0, books: 0, volume: None, started: true,
               pico8: None, portmaster: false, handheld: None, board: None }
    }

    #[test]
    fn reads_a_pixel_card() {
        let root = std::env::temp_dir().join("zyperos-installer-cards-pixel");
        let _ = fs::remove_dir_all(&root);
        create_dir_all(root.join("ZyperOS")).unwrap();
        write(root.join("ZyperOS/VERSION"), "0.1.0\n").unwrap();
        create_dir_all(root.join("Roms/NES/.media")).unwrap();
        write(root.join("Roms/NES/Contra (USA).nes"), "").unwrap();
        write(root.join("Roms/NES/.hidden"), "").unwrap();
        create_dir_all(root.join("Roms/PS/Final Fantasy VII")).unwrap();
        create_dir_all(root.join("Music/Band/Album/.media")).unwrap();
        write(root.join("Music/Band/Album/01 Song.flac"), "").unwrap();
        write(root.join("Music/Band/Album/cover.jpg"), "").unwrap();
        write(root.join("Music/Singles.MP3"), "").unwrap();
        create_dir_all(root.join("Audiobooks/A Book")).unwrap();
        write(root.join("Audiobooks/Another.m4b"), "").unwrap();
        write(root.join("Audiobooks/notes.txt"), "").unwrap();

        let mut c = card();
        read_contents(&mut c, &root, Some(dev("pixel2")));
        assert_eq!(c.device, Some(dev("pixel2")));
        assert_eq!((c.os.as_deref(), c.version.as_deref()), (Some("ZyperOS"), Some("0.1.0")));
        assert_eq!((c.games, c.songs, c.books), (2, 2, 2));
        assert_eq!(c.pico8, None);
        // The player's PICO-8, with its version.txt
        create_dir_all(root.join("Bios/PICO-8")).unwrap();
        write(root.join("Bios/PICO-8/pico8_64"), "").unwrap();
        write(root.join("Bios/PICO-8/version.txt"), "0.2.7\n").unwrap();
        read_contents(&mut c, &root, Some(dev("pixel2")));
        assert_eq!(c.pico8.as_deref(), Some("0.2.7"));
        // PortMaster's full installer, for an install with no Wi-Fi: on a
        // card of a device that runs ports
        assert!(!c.portmaster);
        create_dir_all(root.join("Roms/Ports/PortMaster-offline")).unwrap();
        write(root.join("Roms/Ports/PortMaster-offline/Install.Full.PortMaster.sh"), "#!/bin/sh\n").unwrap();
        read_contents(&mut c, &root, Some(dev("pixel2")));
        assert!(c.portmaster);
        read_contents(&mut c, &root, Some(dev("r36s")));
        assert!(c.portmaster, "the R36S runs ports too");
        // A card with no ZyperOS isn't asked
        let mut other = card();
        read_contents(&mut other, &root, None);
        assert_eq!(other.pico8, None);
        assert!(!other.portmaster);
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn reads_a_card_from_before_zyperos() {
        let root = std::env::temp_dir().join("zyperos-installer-cards-tortos");
        let _ = fs::remove_dir_all(&root);
        create_dir_all(root.join("TortOS")).unwrap();
        write(root.join("TortOS/VERSION"), "2.1.1\n").unwrap();
        let mut c = card();
        read_contents(&mut c, &root, Some(dev("pixel2")));
        assert_eq!((c.os.as_deref(), c.version.as_deref()), (Some("TortOS"), Some("2.1.1")));
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn reads_a_native_brick_card() {
        let root = std::env::temp_dir().join("zyperos-installer-cards-native-brick");
        let _ = fs::remove_dir_all(&root);
        create_dir_all(root.join("ZyperOS")).unwrap();
        write(root.join("ZyperOS/VERSION"), "0.1.0\n").unwrap();
        create_dir_all(root.join("Roms/NES")).unwrap();
        write(root.join("Roms/NES/Contra (USA).nes"), "").unwrap();
        let mut c = card();
        read_contents(&mut c, &root, Some(dev("brick")));
        assert_eq!(c.device, Some(dev("brick")));
        assert_eq!(c.version.as_deref(), Some("0.1.0"));
        assert_eq!(c.games, 1);
        let _ = fs::remove_dir_all(&root);
    }

    /// lsblk as Ubuntu 22.04 prints it, with a Pixel 2's card in a USB reader
    /// (TORTOS mounted by the desktop), the system's own disk, and an empty
    /// reader slot.
    #[cfg(target_os = "linux")]
    #[test]
    fn reads_lsblk() {
        let json = r#"{"blockdevices": [
          {"name":"sda","path":"/dev/sda","size":512110190592,"rm":false,"hotplug":false,"type":"disk","model":"Samsung SSD","label":null,"mountpoint":null,
           "children":[{"name":"sda1","path":"/dev/sda1","size":512109142016,"rm":false,"hotplug":false,"type":"part","model":null,"label":null,"mountpoint":"/"}]},
          {"name":"sdb","path":"/dev/sdb","size":62534975488,"rm":true,"hotplug":true,"type":"disk","model":"USB3.0 CRW -SD","label":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":67108864,"rm":true,"hotplug":true,"type":"part","model":null,"label":"PX2BOOT","mountpoint":null},
                       {"name":"sdb2","path":"/dev/sdb2","size":268435456,"rm":true,"hotplug":true,"type":"part","model":null,"label":"rootfs","mountpoint":"/media/user/rootfs"},
                       {"name":"sdb3","path":"/dev/sdb3","size":62199431168,"rm":true,"hotplug":true,"type":"part","model":null,"label":"ZYPEROS","mountpoint":"/media/nonexistent/ZYPEROS"}]},
          {"name":"sdc","path":"/dev/sdc","size":0,"rm":true,"hotplug":true,"type":"disk","model":"Card Reader","label":null,"mountpoint":null}
        ]}"#;
        let cards = system::parse(json);
        assert_eq!(cards.len(), 1, "only the card: not the system disk, not the empty slot");
        assert_eq!(cards[0].id, "/dev/sdb");
        assert_eq!(cards[0].name, "ZYPEROS");
        assert_eq!(cards[0].device, Some(dev("pixel2")));
        assert!(!cards[0].locked);
        let locked = json.replace(r#""size":62534975488,"rm":true,"#, r#""size":62534975488,"rm":true,"ro":true,"#);
        assert!(system::parse(&locked)[0].locked, "a card with its lock switch down");
        // And the strings older lsblk printed
        let old = json.replace("\"rm\":true", "\"rm\":\"1\"").replace("\"size\":62534975488", "\"size\":\"62534975488\"");
        assert_eq!(system::parse(&old).len(), 1);
    }

    /// A Brick card with its own system, started (TORTOS made by its first
    /// start) and not, with the desktop mounting its squashfs root as well.
    #[cfg(target_os = "linux")]
    #[test]
    fn reads_lsblk_brick() {
        let started = r#"{"blockdevices": [
          {"name":"sdb","path":"/dev/sdb","size":63864569856,"rm":true,"hotplug":true,"type":"disk","model":"USB3.0 CRW -SD","label":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":67108864,"rm":true,"hotplug":true,"type":"part","model":null,"label":"BRICKBOOT","mountpoint":"/media/user/BRICKBOOT"},
                       {"name":"sdb2","path":"/dev/sdb2","size":268435456,"rm":true,"hotplug":true,"type":"part","model":null,"label":null,"mountpoint":"/media/user/disk"},
                       {"name":"sdb3","path":"/dev/sdb3","size":16777216,"rm":true,"hotplug":true,"type":"part","model":null,"label":null,"mountpoint":null},
                       {"name":"sdb4","path":"/dev/sdb4","size":63508054016,"rm":true,"hotplug":true,"type":"part","model":null,"label":"TORTOS","mountpoint":"/media/nonexistent/TORTOS"}]}
        ]}"#;
        let cards = system::parse(started);
        assert_eq!(cards.len(), 1);
        assert_eq!((cards[0].name.as_str(), cards[0].started), ("TORTOS", true));
        assert_eq!(cards[0].device, Some(dev("brick")));
        assert_eq!(cards[0].volume.as_deref(), Some("/media/nonexistent/TORTOS"), "the games partition, not the root");

        let fresh = started.replace(r#",
                       {"name":"sdb4","path":"/dev/sdb4","size":63508054016,"rm":true,"hotplug":true,"type":"part","model":null,"label":"TORTOS","mountpoint":"/media/nonexistent/TORTOS"}"#, "");
        let cards = system::parse(&fresh);
        assert_eq!((cards[0].started, cards[0].volume.as_deref()), (false, None), "never the root");
        assert_eq!(cards[0].device, Some(dev("brick")));
    }

    /// A Brick card whose games partition the desktop hasn't mounted: that one
    /// is to be mounted, never its Linux system partitions, never another disk
    #[cfg(target_os = "linux")]
    #[test]
    fn finds_partitions_to_mount() {
        let json = r#"{"blockdevices": [
          {"name":"sda","path":"/dev/sda","size":512110190592,"rm":false,"hotplug":false,"type":"disk","model":"SSD","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sda1","path":"/dev/sda1","size":512109142016,"rm":false,"hotplug":false,"type":"part","model":null,"label":null,"fstype":"vfat","mountpoint":null}]},
          {"name":"sdb","path":"/dev/sdb","size":126437294080,"rm":true,"hotplug":true,"type":"disk","model":"USB3.0 CRW -SD","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":67108864,"rm":true,"hotplug":true,"type":"part","model":null,"label":"BRICKBOOT","fstype":"vfat","mountpoint":"/media/ubuntu/BRICKBOOT"},
                       {"name":"sdb2","path":"/dev/sdb2","size":268435456,"rm":true,"hotplug":true,"type":"part","model":null,"label":null,"fstype":"squashfs","mountpoint":null},
                       {"name":"sdb3","path":"/dev/sdb3","size":16777216,"rm":true,"hotplug":true,"type":"part","model":null,"label":null,"fstype":"ext4","mountpoint":null},
                       {"name":"sdb4","path":"/dev/sdb4","size":126084972544,"rm":true,"hotplug":true,"type":"part","model":null,"label":"TORTOS","fstype":"exfat","mountpoint":null}]}
        ]}"#;
        assert_eq!(system::unmounted(json), vec![("/dev/sdb".to_string(), "/dev/sdb4".to_string())]);
    }

    /// Every kind of disk at once, as util-linux 2.41.5's lsblk printed them
    /// on Linux 6.12 with each one on QEMU's USB, SD and eMMC controllers and
    /// a two-slot reader from Linux's own mass storage gadget
    #[cfg(target_os = "linux")]
    const EVERY_KIND: &str = include_str!("../testdata/lsblk/every-kind.json");

    #[cfg(target_os = "linux")]
    #[test]
    fn a_fixed_disk_is_never_a_card() {
        let disks = |json: &str| {
            let cards = system::cards_in(json, &|name| name == "mmcblk0");
            for c in &cards {
                assert_eq!(writable_in(&cards, &c.id, c.size_bytes).is_ok(), !c.fixed, "{c:?}");
            }
            let ids = |fixed| cards.iter().filter(|c| c.fixed == fixed).map(|c| c.id.clone()).collect::<Vec<_>>();
            (ids(false), ids(true))
        };
        let (cards, fixed) = disks(EVERY_KIND);
        assert_eq!(cards, ["/dev/sdb", "/dev/sdc", "/dev/sde", "/dev/mmcblk0"],
                   "a stick, a card in a reader, the full slot of two, a card in the computer's own slot");
        assert_eq!(fixed, ["/dev/sda", "/dev/sdd"], "a USB SSD and a USB hard drive, said so and never written");
        // Not there at all: the soldered eMMC (mmcblk1), the reader's empty
        // slot (sdf) and the system's own disk (vda)

        // On a USB port the computer marks as one things come out of, HOTPLUG
        // is 1 for all that is on it
        let hot = EVERY_KIND.replace(r#""hotplug": false"#, r#""hotplug": true"#);
        assert_eq!(disks(&hot), (cards.clone(), fixed.clone()));
        // The strings lsblk printed before util-linux 2.33
        let old = EVERY_KIND.replace(": true", r#": "1""#).replace(": false", r#": "0""#);
        let mut old: serde_json::Value = serde_json::from_str(&old).unwrap();
        for d in old["blockdevices"].as_array_mut().unwrap() {
            d["size"] = d["size"].to_string().into();
        }
        assert_eq!(disks(&old.to_string()), (cards, fixed));
    }

    /// A fixed USB disk is listed for the page to say why, and nothing of it
    /// is mounted
    #[cfg(target_os = "linux")]
    #[test]
    fn mounts_nothing_of_a_fixed_disk() {
        let json = r#"{"blockdevices": [
          {"name":"sdb","path":"/dev/sdb","size":2000398934016,"rm":false,"tran":"usb","ro":false,"type":"disk","vendor":"WD","model":"Elements","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":2000397868544,"rm":false,"tran":null,"ro":false,"type":"part","vendor":null,"model":null,"label":"BACKUP","fstype":"exfat","mountpoint":null}]}
        ]}"#;
        let cards = system::parse(json);
        assert_eq!((cards.len(), cards[0].fixed, cards[0].volume.as_deref()), (1, true, None));
        assert_eq!(writable_in(&cards, "/dev/sdb", 2000398934016), Err(FIXED_REFUSED.into()));
        assert!(system::unmounted(json).is_empty());
    }

    /// An internal disk on a SATA port that takes a disk while the computer
    /// runs, which some kernels call removable
    #[cfg(target_os = "linux")]
    #[test]
    fn an_internal_disk_called_removable_is_no_card() {
        let json = r#"{"blockdevices": [
          {"name":"sdb","path":"/dev/sdb","size":250059350016,"rm":true,"tran":"BUS","ro":false,"type":"disk","vendor":"ATA","model":"Samsung SSD 860","label":null,"fstype":null,"mountpoint":null,"mountpoints":[null]}
        ]}"#;
        for bus in ["sata", "ata", "sas", "nvme"] {
            let cards = system::parse(&json.replace("BUS", bus));
            assert_eq!(writable_in(&cards, "/dev/sdb", 250059350016), Err(FIXED_REFUSED.into()), "{bus}");
        }
        let usb = system::parse(&json.replace("BUS", "usb"));
        assert_eq!(writable_in(&usb, "/dev/sdb", 250059350016), Ok(()));
    }

    /// A system on btrfs whose whole disk is at a folder in /mnt too, the one
    /// mount lsblk's MOUNTPOINT names; and a card mounted at /mnt by hand
    #[cfg(target_os = "linux")]
    #[test]
    fn knows_the_system_by_any_of_its_mounts() {
        let json = r#"{"blockdevices": [
          {"name":"sdb","path":"/dev/sdb","size":62534975488,"rm":true,"tran":"usb","ro":false,"type":"disk","vendor":"SanDisk","model":"Ultra","label":null,"fstype":null,"mountpoint":null,"mountpoints":[null],
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":62533926912,"rm":true,"tran":null,"ro":false,"type":"part","vendor":null,"model":null,"label":null,"fstype":"btrfs","mountpoint":"/mnt/whole","mountpoints":["/mnt/whole","ALSO"]}]}
        ]}"#;
        assert!(system::parse(&json.replace("ALSO", "/")).is_empty());
        assert_eq!(system::parse(&json.replace("ALSO", "/mnt")).len(), 1);
    }

    /// A USB stick with an encrypted Linux the computer runs from: its root is
    /// inside a partition, not on it
    #[cfg(target_os = "linux")]
    #[test]
    fn never_offers_an_encrypted_system_stick() {
        let json = r#"{"blockdevices": [
          {"name":"sdb","path":"/dev/sdb","size":62534975488,"rm":true,"tran":"usb","ro":false,"type":"disk","vendor":"SanDisk","model":"Ultra","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":62533926912,"rm":true,"tran":null,"ro":false,"type":"part","vendor":null,"model":null,"label":null,"fstype":"crypto_LUKS","mountpoint":null,
            "children":[{"name":"root","path":"/dev/mapper/root","size":62517149696,"rm":false,"tran":null,"ro":false,"type":"crypt","vendor":null,"model":null,"label":null,"fstype":"ext4","mountpoint":"MOUNT"}]}]}
        ]}"#;
        assert!(system::parse(&json.replace("MOUNT", "/")).is_empty());
        assert_eq!(system::parse(&json.replace("MOUNT", "/media/user/private")).len(), 1);
    }

    /// A live USB stick the system runs from is never offered, removable as
    /// it is; a card and a flash drive mounted where desktops mount them are
    #[cfg(target_os = "linux")]
    #[test]
    fn never_offers_a_live_stick() {
        let json = r#"{"blockdevices": [
          {"name":"sda","path":"/dev/sda","size":128043712512,"rm":true,"hotplug":true,"type":"disk","model":"USB stick","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sda1","path":"/dev/sda1","size":6442450944,"rm":true,"hotplug":true,"type":"part","model":null,"label":"Ubuntu 26.04.1 LTS amd64","fstype":"iso9660","mountpoint":"/cdrom"},
                       {"name":"sda2","path":"/dev/sda2","size":5242880,"rm":true,"hotplug":true,"type":"part","model":null,"label":"ESP","fstype":"vfat","mountpoint":"/run/media/ubuntu/ESP"},
                       {"name":"sda4","path":"/dev/sda4","size":121000000000,"rm":true,"hotplug":true,"type":"part","model":null,"label":"writable","fstype":"ext4","mountpoint":"/var/crash"}]},
          {"name":"sdb","path":"/dev/sdb","size":2021654016,"rm":true,"hotplug":true,"type":"disk","model":"Flash","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":2019229696,"rm":true,"hotplug":true,"type":"part","model":null,"label":"SYSTEMS","fstype":"exfat","mountpoint":"/run/media/ubuntu/SYSTEMS"}]}
        ]}"#;
        let cards = system::parse(json);
        assert_eq!(cards.iter().map(|c| c.id.as_str()).collect::<Vec<_>>(), vec!["/dev/sdb"]);
        assert!(system::unmounted(json).is_empty(), "nothing of the live stick's is mounted by the installer");
    }

    /// The second card's drive's product, as usbdrive gives it (inquiry.h's
    /// INQUIRY_SECOND_PRODUCT, held to it by refuses_the_second_card_drive_too)
    const SECOND_CARD_PRODUCT: &str = "Second card";

    /// A handheld's Flash Drive beside a card in a reader: the drive is the
    /// whole disk's ZYPEROS (exFAT, no partition table, mounted as the disk
    /// itself), and lsblk's VENDOR is the drive's inquiry vendor, padded to
    /// its 8 characters (sysfs device/vendor). Listed, never writable; and
    /// one from a handheld that named its drive "ZyperOS R36S card" too
    #[cfg(target_os = "linux")]
    #[test]
    fn knows_a_flash_drive_lsblk() {
        let json = r#"{"blockdevices": [
          {"name":"sdb","path":"/dev/sdb","size":59861106688,"rm":true,"hotplug":true,"ro":false,"type":"disk","vendor":"ZyperOS ","model":"Games partition","label":"ZYPEROS","fstype":"exfat","mountpoint":"/media/user/ZYPEROS"},
          {"name":"sdc","path":"/dev/sdc","size":62534975488,"rm":true,"hotplug":true,"ro":false,"type":"disk","vendor":"Generic-","model":"SD/MMC","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sdc1","path":"/dev/sdc1","size":62533926912,"rm":true,"hotplug":true,"ro":false,"type":"part","vendor":null,"model":null,"label":"ZYPEROS","fstype":"exfat","mountpoint":"/media/user/ZYPEROS1"}]}
        ]}"#;
        let cards = system::parse(json);
        assert_eq!(cards.len(), 2, "both listed: the page says what the Flash Drive is");
        assert!(cards[0].flash_drive, "{:?}", cards[0]);
        // Its volume, for the handheld's note on it (drive.rs), as on macOS
        assert_eq!((cards[0].name.as_str(), cards[0].device, cards[0].volume.as_deref()),
                   ("ZYPEROS", None, Some("/media/user/ZYPEROS")));
        assert!(!cards[1].flash_drive, "a card in a reader with a ZYPEROS partition is a card");
        assert_eq!(writable_in(&cards, "/dev/sdb", 59861106688), Err(flash_drive_refused()));
        assert_eq!(writable_in(&cards, "/dev/sdc", 62534975488), Ok(()));
        assert!(system::unmounted(json).is_empty(), "nothing of the Flash Drive's is mounted by the installer");
        // A handheld from before, whose drive said it was the card
        let old = json.replace(r#""model":"Games partition""#, r#""model":"R36S card""#);
        assert!(system::parse(&old)[0].flash_drive);
        // And with no VENDOR at all (a column lsblk had empty), not one
        let none = json.replace(r#""vendor":"ZyperOS ""#, r#""vendor":null"#);
        assert!(!system::parse(&none)[0].flash_drive);
        // A handheld with a second card slot: its second card as a second
        // drive of the same Flash Drive, its own label and product
        let two = r#"{"blockdevices": [
          {"name":"sdb","path":"/dev/sdb","size":59861106688,"rm":true,"hotplug":true,"ro":false,"type":"disk","vendor":"ZyperOS ","model":"Games partition","label":"ZYPEROS","fstype":"exfat","mountpoint":"/media/user/ZYPEROS"},
          {"name":"sdd","path":"/dev/sdd","size":255869321216,"rm":true,"hotplug":true,"ro":false,"type":"disk","vendor":"ZyperOS ","model":"MODEL","label":"GAMES","fstype":"exfat","mountpoint":"/media/user/GAMES"}
        ]}"#
        .replace("MODEL", SECOND_CARD_PRODUCT);
        let cards = system::parse(&two);
        assert_eq!(cards.len(), 2, "both drives listed");
        assert!(cards[1].flash_drive, "the second card's drive taken for a card: {:?}", cards[1]);
        assert_eq!(writable_in(&cards, "/dev/sdd", 255869321216), Err(flash_drive_refused()));
        assert!(system::unmounted(&two).is_empty(), "nothing of the second card's drive is mounted by the installer");
    }

    /// lsblk output captured on a real machine, parsed: LSBLK_JSON=file
    /// cargo test lsblk_file -- --ignored --nocapture
    #[cfg(target_os = "linux")]
    #[test]
    #[ignore]
    fn lsblk_file() {
        let json = fs::read_to_string(std::env::var("LSBLK_JSON").expect("LSBLK_JSON")).unwrap();
        for c in system::parse(&json) {
            println!("{c:?}");
        }
    }

    /// What this computer's cards are, printed: `cargo test print_cards --
    /// --ignored --nocapture`. Reads only.
    #[test]
    #[ignore]
    fn print_cards() {
        for c in list() {
            println!("{c:?}");
        }
    }

    /// Windows' STORAGE_DEVICE_DESCRIPTOR for a handheld's Flash Drive, as
    /// USBSTOR fills it from the drive's inquiry: removable, its vendor and
    /// product at the offsets the head gives
    #[test]
    fn reads_the_windows_descriptor() {
        let mut out = vec![0u8; 36];
        out[10] = 1;
        let at = |out: &mut Vec<u8>, field: usize, s: &str| {
            let offset = out.len() as u32;
            out[field..field + 4].copy_from_slice(&offset.to_le_bytes());
            out.extend_from_slice(s.as_bytes());
            out.push(0);
        };
        at(&mut out, 12, "ZyperOS ");
        at(&mut out, 16, "Games partition ");
        let d = described(&out).unwrap();
        assert_eq!(d, Described { removable: true, vendor: "ZyperOS".into(), product: "Games partition".into() });
        assert!(flash_drive_vendor(&d.vendor));
        // A card reader's: no vendor string at all (offset 0)
        out[12..16].copy_from_slice(&0u32.to_le_bytes());
        assert_eq!(described(&out).unwrap().vendor, "");
        assert!(!flash_drive_vendor(""));
        assert_eq!(described(&out[..20]), None, "too short to be one");
    }

    /// Nothing but a card, there now at the size confirmed and not locked,
    /// is written; a handheld's Flash Drive never, and the reason is its own
    #[test]
    fn writes_only_a_card() {
        let mut flash = card();
        flash.flash_drive = true;
        flash.size_bytes = 8;
        let mut locked = card();
        locked.id = "l".into();
        locked.locked = true;
        let mut ok = card();
        ok.id = "c".into();
        let cards = [flash, locked, ok];
        assert_eq!(writable_in(&cards, "c", 0), Ok(()));
        assert_eq!(writable_in(&cards, "t", 8), Err(flash_drive_refused()));
        assert!(flash_drive_refused().starts_with("This is a handheld's Flash Drive: only the ZYPEROS part of its card."));
        assert!(flash_drive_refused().ends_with("Nothing was written."));
        assert!(writable_in(&cards, "l", 0).is_err());
        assert!(writable_in(&cards, "c", 1).is_err(), "another size: another card");
        assert!(writable_in(&cards, "x", 0).is_err());
    }

    /// The page says what the installer says of a Flash Drive (app.js's
    /// FLASH_DRIVE)
    #[test]
    fn the_page_says_what_a_flash_drive_is() {
        let js = include_str!("../../ui/app.js");
        assert!(js.contains(&format!("const FLASH_DRIVE = {};", serde_json::to_string(FLASH_DRIVE).unwrap())),
                "app.js's FLASH_DRIVE is not cards.rs's");
    }

    /// One of usbdrive's inquiries (plastron's package/usbdrive/src/
    /// inquiry.h, `#define NAME "..."`), split as f_mass_storage answers
    /// INQUIRY with it: its first 8 characters the vendor, the next 16 the
    /// product, each with its padding off
    fn usbdrive_inquiry(name: &str) -> (String, String) {
        let repo = Path::new(env!("CARGO_MANIFEST_DIR")).join("../..");
        let header = fs::read_to_string(repo.join("plastron/buildroot/package/usbdrive/src/inquiry.h")).unwrap();
        let inquiry = header
            .lines()
            .find_map(|l| l.trim().strip_prefix(&format!("#define {name} ")).map(str::trim))
            .and_then(|v| v.strip_prefix('"')?.strip_suffix('"'))
            .unwrap_or_else(|| panic!("inquiry.h's {name}"));
        let padded: String = format!("{inquiry:<28}");
        (padded[..8].trim_end().to_string(), padded[8..24].trim_end().to_string())
    }

    /// The vendor the installer knows a Flash Drive by is the one a handheld
    /// gives it: usbdrive's inquiry (plastron's package/usbdrive/src/
    /// inquiry.h), as f_mass_storage splits it, its first 8 characters
    #[test]
    fn knows_the_flash_drive_by_what_usbdrive_says() {
        let (vendor, _) = usbdrive_inquiry("INQUIRY");
        assert!(flash_drive_vendor(&vendor), "usbdrive's vendor is {vendor:?}, not {FLASH_DRIVE_VENDOR}");
    }

    /// A handheld with a second card slot gives the computer its second card
    /// too, as a second drive of the same Flash Drive (usbdrive's lun.1,
    /// inquiry.h's INQUIRY_SECOND): its partition with no partition table,
    /// where a card image would land inside the card's own files. The same
    /// vendor, so it is refused as the first drive is, whatever its product;
    /// here as Windows reads it (USBSTOR's descriptor), and as every system
    /// lists it (the tests of lsblk and diskutil, each on its own system)
    #[test]
    fn refuses_the_second_card_drive_too() {
        let (vendor, product) = usbdrive_inquiry("INQUIRY_SECOND");
        let (_, games) = usbdrive_inquiry("INQUIRY");
        assert!(flash_drive_vendor(&vendor), "the second card's drive says {vendor:?}, not {FLASH_DRIVE_VENDOR}");
        assert!(!product.is_empty() && product != games, "the second card's drive is {product:?}, as the first");
        assert_eq!(product, SECOND_CARD_PRODUCT, "inquiry.h's second product is not the one the tests list");
        let mut out = vec![0u8; 36];
        out[10] = 1;
        let at = |out: &mut Vec<u8>, field: usize, s: &str| {
            let offset = out.len() as u32;
            out[field..field + 4].copy_from_slice(&offset.to_le_bytes());
            out.extend_from_slice(s.as_bytes());
            out.push(0);
        };
        at(&mut out, 12, &format!("{vendor:<8}"));
        at(&mut out, 16, &format!("{product:<16}"));
        let d = described(&out).unwrap();
        assert_eq!(d, Described { removable: true, vendor: vendor.clone(), product: product.clone() });
        assert!(flash_drive_vendor(&d.vendor), "Windows' descriptor of the second card's drive not refused");
        let mut second = card();
        second.flash_drive = flash_drive_vendor(&d.vendor);
        second.size_bytes = 255869321216;
        assert_eq!(writable_in(&[second], "t", 255869321216), Err(flash_drive_refused()));
    }

    #[test]
    fn a_blank_card_is_no_device() {
        let root = std::env::temp_dir().join("zyperos-installer-cards-blank");
        let _ = fs::remove_dir_all(&root);
        create_dir_all(root.join("ZyperOS")).unwrap();
        let mut c = card();
        read_contents(&mut c, &root, None);
        assert_eq!((c.device, c.os.as_deref()), (None, None), "a folder alone, without a boot partition, is not a system");
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn knows_the_games_partition() {
        assert!(is_games("ZYPEROS") && is_games("TORTOS"));
        assert!(!is_games("PX2BOOT") && !is_games("rootfs") && !is_games(""));
        assert_eq!(system_of("PX2BOOT"), Some(dev("pixel2")));
        assert_eq!(system_of("BRICKBOOT"), Some(dev("brick")));
        assert_eq!(system_of("SMARTBOOT"), Some(dev("smartpro")));
        assert_eq!(system_of("R36SBOOT"), Some(dev("r36s")));
        assert_eq!(system_of("G350BOOT"), Some(dev("g350")));
        assert_eq!(system_of("SMARTSBOOT"), Some(dev("smartpros")));
        assert_eq!(system_of("RG35XXSP"), Some(dev("rg35xxsp")));
        assert_eq!(system_of("EMUELEC"), None);
    }

    /// The card layout (where an update starts) and the closed files are
    /// each a fact of their own: the Smart Pro S has the Brick's layout and
    /// update on an image of its own, whose closed files are what its own
    /// build lists
    #[test]
    fn the_layout_and_the_closed_files_are_each_its_own() {
        let at = |id| dev(id).spec().boot_loader_at;
        // The Brick's layout, and so its update
        for id in ["brick", "smartpro", "brickpro", "smartpros"] {
            assert_eq!(at(id), 128 * 1024, "{id}");
        }
        // The Pixel 2's
        for id in ["pixel2", "r36s", "g350", "rgb20s"] {
            assert_eq!(at(id), 32 * 1024, "{id}");
        }
        // The H700's: its boot ROM reads 8 KiB in
        assert_eq!(at("rg35xxsp"), 8 * 1024);
        // The Brick's system's closed files, which the Pixel 2's has none of
        assert!(dev("brick").spec().closed && dev("smartpro").spec().closed && dev("brickpro").spec().closed);
        assert!(!dev("pixel2").spec().closed && !dev("r36s").spec().closed && !dev("g350").spec().closed && !dev("rgb20s").spec().closed);
        // The Smart Pro S's image is its own, not the Brick's
        assert!(!dev("smartpros").carried() && dev("smartpros").image() == dev("smartpros"));
    }

    /// The page offers the devices this installer's release carries from the
    /// start (app.js's CARRIED): config/devices, the list tools/release.sh
    /// builds an image for each of, every one a device this installer knows
    #[test]
    fn the_page_offers_the_devices_its_release_carries() {
        let config = include_str!("../../../config/devices");
        let carried: Vec<&str> =
            config.lines().map(str::trim).filter(|l| !l.is_empty() && !l.starts_with('#')).collect();
        assert!(carried.contains(&"pixel2"), "config/devices: {carried:?}");
        for id in &carried {
            assert!(Device::from_id(id).is_some(), "config/devices names {id}, which this installer doesn't know");
        }
        let js = include_str!("../../ui/app.js");
        let start = js.find("/* carried-devices */").expect("app.js's CARRIED") + "/* carried-devices */".len();
        let end = js.find("/* /carried-devices */").expect("its end");
        let page: Vec<String> = serde_json::from_str(&js[start..end]).unwrap();
        assert_eq!(page, carried, "app.js's CARRIED is not config/devices");
    }

    #[test]
    fn names_each_device_as_zyperos_does() {
        for d in Device::all() {
            assert_eq!(Device::from_id(d.id()), Some(d));
            // The page gets the same word from serde as from id()
            assert_eq!(serde_json::to_string(&d).unwrap(), format!("\"{}\"", d.id()));
        }
        assert_eq!(Device::from_id("pixel2"), Some(dev("pixel2")));
        assert_eq!(Device::from_id("brick"), Some(dev("brick")));
        assert_eq!(Device::from_id("Pixel2"), None);
        assert_eq!(Device::from_id("brickpro"), Some(dev("brickpro")));
        assert_eq!(Device::from_id("tg4070"), None);
    }

    /// Each device's facts as the installer had them when each was its own
    /// match arm: its order on the page, its name, its boot label, its test
    /// image's variable, where its card's boot loader starts (its update),
    /// whether its images list closed files, and whether its board is picked
    #[test]
    fn each_devices_facts_are_as_they_were() {
        let rows: Vec<_> = Device::all()
            .map(|d| {
                let s = d.spec();
                (s.id, s.name, s.the, s.boot_label, s.image_var, s.boot_loader_at >> 10, s.closed, !s.boards.is_empty())
            })
            .collect();
        assert_eq!(
            rows,
            [
                ("pixel2", "GKD Pixel 2", "the GKD Pixel 2", "PX2BOOT", "ZYPEROS_IMAGE", 32, false, false),
                ("brick", "TrimUI Brick", "the TrimUI Brick", "BRICKBOOT", "ZYPEROS_BRICK_IMAGE", 128, true, false),
                ("smartpro", "TrimUI Smart Pro", "the TrimUI Smart Pro", "SMARTBOOT", "ZYPEROS_SMARTPRO_IMAGE", 128, true, false),
                ("r36s", "R36S", "the R36S", "R36SBOOT", "ZYPEROS_R36S_IMAGE", 32, false, true),
                ("brickpro", "TrimUI Brick Pro", "the TrimUI Brick Pro", "BRICKBOOT", "ZYPEROS_BRICK_IMAGE", 128, true, false),
                ("g350", "BatleXP G350", "the BatleXP G350", "G350BOOT", "ZYPEROS_G350_IMAGE", 32, false, false),
                ("smartpros", "TrimUI Smart Pro S", "the TrimUI Smart Pro S", "SMARTSBOOT", "ZYPEROS_SMARTPROS_IMAGE", 128, true, false),
                ("rgb20s", "Powkiddy RGB20S", "the Powkiddy RGB20S", "R36SBOOT", "ZYPEROS_R36S_IMAGE", 32, false, false),
                ("rg35xxsp", "Anbernic RG35XX SP", "the Anbernic RG35XX SP", "RG35XXSP", "ZYPEROS_RG35XXSP_IMAGE", 8, false, false),
            ]
        );
        assert_eq!(dev("r36s").spec().boards, &crate::r36s::BOARDS[..]);
    }

    /// The Brick Pro on the Brick's image and the RGB20S on the R36S's, the
    /// handhelds another's image carries here; a Brick's card is the
    /// Brick's, an R36S's the R36S's
    #[test]
    fn the_carried_handhelds_are_on_their_images() {
        let pro = dev("brickpro");
        assert!(pro.carried() && pro.image() == dev("brick"));
        let rgb = dev("rgb20s");
        assert!(rgb.carried() && rgb.image() == dev("r36s"));
        for d in Device::all().filter(|&d| d != pro && d != rgb) {
            assert!(!d.carried() && d.image() == d, "{d:?}");
        }
        assert_eq!(system_of("BRICKBOOT"), Some(dev("brick")), "a BRICKBOOT card is the Brick's system");
        assert_eq!(system_of("R36SBOOT"), Some(dev("r36s")), "an R36SBOOT card is the R36S's system");
    }

    /// The plastron flavor that builds handheld `id`'s image
    /// (board/<board>/<flavor>.flavor whose DEVICE is `id`, as plastron's
    /// scripts/flavor.sh finds it): its board's folder, and its Buildroot
    /// config as the build merges it, the defconfig then each fragment
    fn flavor_of(repo: &Path, id: &str) -> (std::path::PathBuf, String) {
        let boards = repo.join("plastron/buildroot/board");
        let mut found = Vec::new();
        for board in fs::read_dir(&boards).unwrap().flatten() {
            for f in fs::read_dir(board.path()).unwrap().flatten() {
                let name = f.file_name().to_string_lossy().to_string();
                if !name.ends_with(".flavor") {
                    continue;
                }
                let text = fs::read_to_string(f.path()).unwrap();
                let get = |key: &str| text.lines().find_map(|l| l.strip_prefix(&format!("{key}="))).unwrap_or("").to_string();
                if get("DEVICE") == id {
                    let mut config = fs::read_to_string(repo.join("plastron/buildroot/configs").join(get("DEFCONFIG"))).unwrap();
                    for fragment in get("FRAGMENTS").split_whitespace() {
                        config += &fs::read_to_string(boards.join(fragment)).unwrap();
                    }
                    found.push((board.path(), config));
                }
            }
        }
        assert_eq!(found.len(), 1, "{id}: the flavors that build it");
        found.pop().unwrap()
    }

    /// Where a board's card has its boot loader: the u-boot partition's
    /// offset in its genimage.cfg, in bytes
    fn boot_loader_offset(genimage: &str) -> Option<u64> {
        let block = &genimage[genimage.find("partition u-boot {")?..];
        let block = &block[..block.find('}')?];
        let offset = block.lines().find_map(|l| l.trim().strip_prefix("offset = "))?;
        offset.strip_suffix('K')?.parse::<u64>().ok().map(|k| k * 1024)
    }

    /// Whether a Buildroot config builds one of plastron's own packages that
    /// writes a list of the image's closed files in /usr/share/zyperos/closed
    /// (as pvr-ge8300 and xr829-firmware do from board/brick's
    /// closed-files.txt), the lists closed.rs reads out of the image
    fn lists_closed_files(repo: &Path, config: &str) -> bool {
        let packages = repo.join("plastron/buildroot/package");
        fs::read_dir(&packages).unwrap().flatten().any(|p| {
            let name = p.file_name().to_string_lossy().to_string();
            let symbol = format!("BR2_PACKAGE_{}", name.to_uppercase().replace('-', "_"));
            // The last word on it wins, as kconfig merges them
            let on = config.lines().fold(false, |on, l| {
                if l.trim() == format!("{symbol}=y") {
                    true
                } else if l.trim() == format!("# {symbol} is not set") {
                    false
                } else {
                    on
                }
            });
            on && fs::read_to_string(p.path().join(format!("{name}.mk")))
                .is_ok_and(|mk| mk.contains("usr/share/zyperos/closed/"))
        })
    }

    /// Each row says what ZyperOS says of the handheld: its name and boot
    /// label as its profile has them (src/device/<id>_profile.c), its boot
    /// loader where its image's card layout has it (plastron's genimage.cfg),
    /// closed files where its image's build lists them, ports where its build
    /// runs them (config/device/<id>.mk), and no two rows with the same id,
    /// label or variable
    #[test]
    fn each_device_is_as_its_profile_and_build_say() {
        let repo = Path::new(env!("CARGO_MANIFEST_DIR")).join("../..");
        let field = |text: &str, name: &str| -> Option<String> {
            text.lines().find_map(|l| {
                let rest = l.trim().strip_prefix(&format!(".{name} = \""))?;
                Some(rest[..rest.find('"')?].to_string())
            })
        };
        let handhelds = fs::read_to_string(repo.join("config/handhelds")).unwrap();
        for d in Device::all() {
            let s = d.spec();
            assert!(!s.id.is_empty() && s.id.bytes().all(|b| b.is_ascii_lowercase() || b.is_ascii_digit()), "{}", s.id);
            let profile = fs::read_to_string(repo.join(format!("src/device/{}_profile.c", s.id)))
                .unwrap_or_else(|e| panic!("{}'s profile: {e}", s.id));
            assert_eq!(field(&profile, "name").as_deref(), Some(s.name), "{}'s name", s.id);
            assert_eq!(field(&profile, "boot_label").as_deref(), Some(s.boot_label), "{}'s boot label", s.id);
            assert_eq!(s.the, format!("the {}", s.name));
            // Carried where config/handhelds says so ("id image"), and then
            // its image's handheld's build, boot label and image file
            let line = handhelds.lines().find(|l| l.split_whitespace().next() == Some(s.id));
            let carrier = line.and_then(|l| l.split_whitespace().nth(1)).unwrap_or("");
            assert_eq!(s.carried_by, carrier, "{}: config/handhelds' line {line:?}", s.id);
            let i = d.image().spec();
            assert!(!d.carried() || (s.boot_label == i.boot_label && s.image_var == i.image_var), "{}", s.id);
            let build = fs::read_to_string(repo.join(format!("config/device/{}.mk", i.id)))
                .unwrap_or_else(|e| panic!("{}'s build: {e}", s.id));
            // Its image's card layout and build: plastron's flavor for that
            // handheld
            let (board, config) = flavor_of(&repo, i.id);
            let genimage = fs::read_to_string(board.join("genimage.cfg")).unwrap();
            assert_eq!(Some(s.boot_loader_at), boot_loader_offset(&genimage), "{}: {}", s.id, board.display());
            assert_eq!(s.closed, lists_closed_files(&repo, &config), "{}: its image's build's closed-file lists", s.id);
            // Ports where its build carries PortMaster's part (mk/payload.sh's
            // has_helper ports): PortMaster without Wi-Fi only for those
            let helpers = build.lines().find_map(|l| l.strip_prefix("ZYDEV_HELPERS = ")).unwrap_or("");
            assert_eq!(s.ports, helpers.split_whitespace().any(|h| h == "ports"), "{}: ZYDEV_HELPERS {helpers}", s.id);
            assert_eq!(system_of(s.boot_label), Some(d.image()));
            for o in Device::all().filter(|&o| o != d && !o.carried() && !d.carried()) {
                let t = o.spec();
                assert!(t.boot_label != s.boot_label && t.image_var != s.image_var, "{} and {}", s.id, t.id);
            }
        }
    }

    /// The Android app's copy of the devices (installer-data.json) is this
    /// table's, in its order, with the ones a release carries the image of
    /// (config/devices) marked and the image that carries each, and the
    /// Flash Drive's vendor is this one
    #[test]
    fn the_android_app_has_the_same_devices() {
        let data = installer_data();
        let repo = Path::new(env!("CARGO_MANIFEST_DIR")).join("../..");
        let released = fs::read_to_string(repo.join("config/devices")).unwrap();
        let released: Vec<&str> =
            released.lines().map(|l| l.split('#').next().unwrap().trim()).filter(|l| !l.is_empty()).collect();
        let rows = data["handhelds"].as_array().expect("handhelds");
        assert_eq!(rows.len(), DEVICES.len());
        for (row, d) in rows.iter().zip(Device::all()) {
            let s = d.spec();
            assert_eq!(row["id"], s.id);
            assert_eq!(row["name"], s.name, "{}", s.id);
            assert_eq!(row["boot_label"], s.boot_label, "{}", s.id);
            assert_eq!(row["closed"], s.closed, "{}", s.id);
            assert_eq!(row["update_skip"], s.boot_loader_at, "{}", s.id);
            assert_eq!(row["boards"], !s.boards.is_empty(), "{}", s.id);
            assert_eq!(row["carried_by"], s.carried_by, "{}", s.id);
            assert_eq!(row["board"], serde_json::json!(crate::carried::board_of(d).map(|b| b.id)), "{}", s.id);
            assert_eq!(row["released"], released.contains(&d.image().id()), "{}", s.id);
        }
        assert_eq!(data["flash_drive_vendor"], FLASH_DRIVE_VENDOR);
    }

    /// The page's copy of the devices (app.js's DEVICES, which it draws its
    /// device buttons and names from) is this table's, and the line under a
    /// name is the page's own: the Brick Pro's says the TG4040, as TrimUI's
    /// TG4070 (the Brick Pro U) is another chip in the same body
    #[test]
    fn the_page_has_the_same_devices() {
        let js = include_str!("../../ui/app.js");
        let start = js.find("/* devices */").expect("app.js's DEVICES") + "/* devices */".len();
        let end = js.find("/* /devices */").expect("its end");
        let page: serde_json::Value = serde_json::from_str(&js[start..end]).unwrap();
        let want: Vec<serde_json::Value> = Device::all()
            .map(|d| {
                let s = d.spec();
                let note = if s.id == "brickpro" { "TG4040 only" } else { "" };
                serde_json::json!({ "id": s.id, "name": s.name, "the": s.the, "boards": !s.boards.is_empty(),
                "panels": s.panels.is_some(), "ports": s.ports, "closed": s.closed, "image": d.image().id(),
                "note": note })
            })
            .collect();
        assert_eq!(page, serde_json::Value::from(want), "app.js's DEVICES is not cards.rs's DEVICES");
    }

    /// diskutil's two plists for one whole disk, as XML
    #[cfg(target_os = "macos")]
    fn dict(xml: &str) -> plist::Dictionary {
        plist::Value::from_reader_xml(xml.as_bytes()).unwrap().into_dictionary().unwrap()
    }

    /// A handheld's Flash Drive on a Mac: a whole disk whose ZYPEROS is the
    /// disk itself, with no Partitions and its volume on the disk's own
    /// entry, as diskutil lists such a disk (captured 2026-12-09 from an
    /// exFAT image made with no partition table, disk13). Its medium is named
    /// "<vendor> <product> Media" from the drive's inquiry
    /// (IOBlockStorageDriver::acceptNewMedia); the image's was "Apple
    /// read/write Media", a USB drive's bus and kind are a USB drive's.
    #[cfg(target_os = "macos")]
    #[test]
    fn knows_a_flash_drive_diskutil() {
        let disk = dict(r#"<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict>
            <key>Content</key><string></string><key>DeviceIdentifier</key><string>disk13</string>
            <key>MountPoint</key><string>/Volumes/ZYPEROS</string><key>OSInternal</key><false/>
            <key>Size</key><integer>59861106688</integer><key>VolumeName</key><string>ZYPEROS</string>
            </dict></plist>"#);
        let info = |name: &str| {
            dict(&format!(r#"<?xml version="1.0" encoding="UTF-8"?><plist version="1.0"><dict>
                <key>BusProtocol</key><string>USB</string><key>Content</key><string></string>
                <key>DeviceIdentifier</key><string>disk13</string><key>FilesystemType</key><string>exfat</string>
                <key>IORegistryEntryName</key><string>{name}</string><key>MediaName</key><string>{name}</string>
                <key>MountPoint</key><string>/Volumes/ZYPEROS</string><key>RemovableMedia</key><true/>
                <key>TotalSize</key><integer>59861106688</integer><key>VirtualOrPhysical</key><string>Physical</string>
                <key>VolumeName</key><string>ZYPEROS</string><key>WholeDisk</key><true/>
                <key>WritableMedia</key><true/></dict></plist>"#))
        };
        let flash = system::card_of(&disk, &info("ZyperOS Games partition Media")).unwrap();
        assert!(flash.flash_drive, "{flash:?}");
        // Its volume, for the handheld's note on it (drive.rs)
        assert_eq!((flash.name.as_str(), flash.device, flash.volume.as_deref()), ("ZYPEROS", None, Some("/Volumes/ZYPEROS")));
        assert_eq!(writable_in(&[flash], "disk13", 59861106688), Err(flash_drive_refused()));
        // A handheld from before, whose drive said it was the card
        assert!(system::card_of(&disk, &info("ZyperOS R36S card Media")).unwrap().flash_drive);
        // The second card's drive, from a handheld with a second card slot
        let second = system::card_of(&disk, &info(&format!("ZyperOS {SECOND_CARD_PRODUCT} Media"))).unwrap();
        assert!(second.flash_drive, "the second card's drive taken for a card: {second:?}");
        assert_eq!(writable_in(&[second], "disk13", 59861106688), Err(flash_drive_refused()));
        // The same disk from another drive: a flash drive formatted with no
        // partition table, which the installer may erase
        let stick = system::card_of(&disk, &info("SanDisk Cruzer Blade Media")).unwrap();
        assert!(!stick.flash_drive);
        assert_eq!(writable_in(&[stick], "disk13", 59861106688), Ok(()));
        assert!(system::flash_drive_media("ZyperOS Games partition Media"));
        assert!(!system::flash_drive_media("ZyperOSX Media") && !system::flash_drive_media("Generic ZyperOS Media"));
    }

    #[cfg(target_os = "macos")]
    #[test]
    fn names_the_whole_disk() {
        assert_eq!(system::whole("disk0s2"), "disk0");
        assert_eq!(system::whole("disk28"), "disk28");
        assert_eq!(system::whole("disk3s1s1"), "disk3");
        assert_eq!(system::whole(""), "");
    }
}
