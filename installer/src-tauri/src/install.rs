// Putting ZyperOS on a card: the steps between the button and the writer.
// Both devices' ZyperOS is a card image, written whole for a fresh install or
// its system part for an update (writer.rs).
//
// On macOS and Windows the card is opened here (device.rs). On Linux the
// window isn't root, so the same work runs in a helper the installer starts
// through pkexec: this program again, with `--write` and no window, printing
// its progress a line at a time for the window to read.

use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};

use crate::writer::Progress;

#[derive(Debug, Clone, Copy, PartialEq)]
pub enum Action {
    /// The system part: from the card's boot loader through its root, where
    /// the image's handheld has them (update_skip)
    Update,
    /// A fresh install: the image says which table it has
    Fresh,
}

impl Action {
    pub fn parse(s: &str) -> Option<Action> {
        match s {
            "update" => Some(Action::Update),
            "fresh" => Some(Action::Fresh),
            _ => None,
        }
    }
    #[cfg_attr(not(target_os = "linux"), allow(dead_code))]
    fn word(self) -> &'static str {
        match self {
            Action::Update => "update",
            Action::Fresh => "fresh",
        }
    }
}

/// The partition an update ends with, the root: what follows it stays (the
/// Brick's layout's state partition, and every card's games partition)
const ROOT: usize = 2;

/// Where an update of a card for the image at `source` starts: its handheld's
/// boot loader (cards::Spec's boot_loader_at), the table before it being the
/// card's own, which stays. From the image itself, which says whose it is by
/// its boot partition's label, never the caller's word: the helper runs this
/// as root.
fn update_skip(source: &Path) -> Result<u64, String> {
    let device = crate::image::device_of(source).map_err(|e| format!("Reading the image: {e}"))?;
    let device = device.ok_or("This image isn't ZyperOS for a handheld this installer knows. Nothing was written.")?;
    Ok(device.spec().boot_loader_at)
}

/// The image's boot partition as it goes on the card: where it starts, and
/// its bytes with what the write puts in it
type BootOver = (u64, std::sync::Arc<Vec<u8>>);

/// The write itself, with the card opened here. What the helper runs, and
/// what macOS and Windows run in the window's process. `source` is the card
/// image; `card_bytes` the card's size, which a GPT is fitted to; `closed`
/// the closed files the image's own lists name (closed.rs), fetched and
/// checked already, which go into the image's boot partition on its way to
/// the card (none for an image that needs none, the Pixel 2's and the
/// R36S's); `pico8` the player's PICO-8 zip, for a card that never started,
/// whose PICO-8 rides along in the same boot partition (pico8.rs); `board`
/// the R36S's board, whose lines (its panel or clone board, and a handheld
/// it names) go in that partition's r36s-boot.txt (r36s.rs), or the panel
/// of a handheld whose panel is picked, for its own boot file (panels.rs;
/// None for every other device, and for a card left to its own default); `handheld`
/// a handheld the image carries (the Brick Pro on the Brick's, the RGB20S on
/// the R36S's), named in that partition's brick-boot.txt or given its board's
/// lines in its r36s-boot.txt (carried.rs; None for every other); `home_off`
/// the systems an erase leaves
/// off the home, which go in that partition's zyperos-home.txt (home.rs;
/// none for every system on, and never for an update).
#[allow(clippy::too_many_arguments)]
pub fn write_here(
    card_id: &str,
    action: Action,
    source: &Path,
    card_bytes: u64,
    closed: &crate::closed::Fetched,
    pico8: Option<&Path>,
    board: Option<&str>,
    handheld: Option<&str>,
    home_off: &[String],
    progress: &mut dyn FnMut(Progress),
    cancel: &AtomicBool,
) -> Result<(), String> {
    let cancelled = || cancel.load(Ordering::Relaxed);
    crate::cards::writable(card_id, card_bytes)?;
    let len = crate::image::size(source).map_err(|e| format!("Reading the image: {e}"))?;
    let plain = || crate::image::open(source);
    // Checked again here, which is root on Linux: exactly these bytes go on
    // the card
    let checked = crate::closed::load_checked(&closed.list, &closed.files)?;
    let p8 = pico8.map(crate::pico8::load).transpose()?;
    // An erase only: an update keeps the started card's own home
    let home = match action {
        Action::Fresh => crate::home::text(home_off)?,
        _ => None,
    };
    let mut folders: Vec<(&str, &crate::closed::Files)> = Vec::new();
    if !checked.is_empty() {
        folders.push((crate::closed::FOLDER, &checked));
    }
    if let Some(p) = &p8 {
        folders.push((crate::pico8::FOLDER, &p.files));
    }
    // An update with no board or panel picked keeps the card's own: the
    // card is opened first and its boot file read on it (cardfile.rs), and
    // the boot partition is made with that panel's line, or the R36S's board
    // lines the card has (r36s.rs, keep_into_boot)
    let keep = board == Some(crate::cards::KEEP);
    if keep && action != Action::Update {
        return Err("Only an update keeps the card's board. Nothing was written.".into());
    }
    // `board` the page's pick, `kept` the card's own r36s-boot.txt to keep
    let mut build = |board: Option<&str>, kept: Option<&str>| -> Result<Option<BootOver>, String> {
        Ok(if folders.is_empty() && board.is_none() && kept.is_none() && handheld.is_none() && home.is_none() {
            None
        } else {
            if p8.is_some() {
                progress(Progress::Pico8 { done: 0, total: 2 });
            }
            let (at, mut boot) = crate::closed::boot_of(&plain)?;
            if !folders.is_empty() {
                boot = crate::closed::into_boot(boot, &folders)?;
            }
            if p8.is_some() {
                progress(Progress::Pico8 { done: 2, total: 2 });
            }
            // The R36S's board's lines in its r36s-boot.txt, or a handheld's
            // panel in its own boot file (panels.rs), read back from the FAT
            // before the card is opened; the writer then compares the card with
            // these bytes, as with every other
            if let Some(board) = board {
                boot = match crate::panels::find(board) {
                    Some(_) => crate::panels::into_boot(boot, board)?,
                    None => crate::r36s::into_boot(boot, board)?,
                };
            }
            if let Some(card) = kept {
                boot = crate::r36s::keep_into_boot(boot, card)?;
            }
            // The handheld the image carries, named in its brick-boot.txt, or
            // its board's lines in r36s-boot.txt (carried.rs), read back the same
            // way: refused for an image from before it
            if let Some(d) = handheld.and_then(crate::cards::Device::from_id) {
                boot = crate::carried::into_card(boot, d)?;
            }
            // The home's systems, read back the same way
            if let Some(home) = &home {
                boot = crate::home::into_boot(boot, home)?;
            }
            Some((at, std::sync::Arc::new(boot)))
        })
    };
    // An update's start, from the image, before the card is opened
    let skip = match action {
        Action::Update => Some(update_skip(source)?),
        Action::Fresh => None,
    };
    let (over, mut card) = if keep {
        let device = crate::image::device_of(source)
            .ok()
            .flatten()
            .filter(|d| d.spec().panels.is_some() || !d.spec().boards.is_empty())
            .ok_or("This image's handheld has no board to keep. Nothing was written.")?;
        let mut card = crate::device::open(card_id)?;
        let over = match device.spec().panels {
            Some(panels) => crate::panels::on_device(&mut card, panels)
                .and_then(|row| build(row.filter(|r| r.panel.is_some()).map(|r| r.id), None)),
            None => crate::cardfile::on_device(&mut card, crate::r36s::BOOT_TXT)
                .and_then(|text| build(None, text.as_deref())),
        };
        match over {
            Ok(over) => (over, card),
            Err(e) => {
                crate::device::close(card, card_id);
                return Err(e);
            }
        }
    } else {
        let over = build(board, None)?;
        let mut card = crate::device::open(card_id)?;
        // An update for the image's own handheld of a card whose
        // brick-boot.txt names one the image carries (a Brick Pro's card
        // chosen as a Brick's, where this computer didn't mount its boot
        // partition for the page to read it): refused, read in place on the
        // card, as the update would write the image's boot partition without
        // the line and the handheld would start as the other
        if action == Action::Update && handheld.is_none() {
            let named = match crate::image::device_of(source) {
                Ok(Some(system)) => crate::carried::on_device(&mut card, system),
                _ => Ok(None),
            };
            match named {
                Ok(None) => {}
                Ok(Some(d)) => {
                    crate::device::close(card, card_id);
                    return Err(format!("This card is for {}: go back to Handheld to choose it. Nothing was written.", d.spec().the));
                }
                Err(e) => {
                    crate::device::close(card, card_id);
                    return Err(e);
                }
            }
        }
        (over, card)
    };
    let open = || -> std::io::Result<Box<dyn std::io::Read + Send>> {
        let image = crate::image::open(source)?;
        Ok(match &over {
            Some((at, boot)) => Box::new(crate::closed::Overlay::new(image, *at, boot.clone())),
            None => image,
        })
    };
    let result = match skip {
        Some(skip) => crate::writer::update(&mut card, &open, len, skip, ROOT, progress, &cancelled).map(|_| ()),
        None => crate::writer::fresh(&mut card, &open, len, card_bytes, progress, &cancelled),
    };
    crate::device::close(card, card_id);
    result
}

/// The write, wherever it has to run: here, or on Linux in the helper.
#[allow(clippy::too_many_arguments)]
pub fn run(
    card_id: &str,
    action: Action,
    source: &Path,
    card_bytes: u64,
    closed: &crate::closed::Fetched,
    pico8: Option<&Path>,
    board: Option<&str>,
    handheld: Option<&str>,
    home_off: &[String],
    progress: &mut dyn FnMut(Progress),
    cancel: &AtomicBool,
) -> Result<(), String> {
    #[cfg(target_os = "linux")]
    return run_helper(card_id, action, source, card_bytes, closed, pico8, board, handheld, home_off, progress, cancel);
    #[cfg(not(target_os = "linux"))]
    return write_here(card_id, action, source, card_bytes, closed, pico8, board, handheld, home_off, progress, cancel);
}

/// No PICO-8 zip, in the helper's arguments; no board; no carried handheld;
/// and no system off the home
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
const NO_PICO8: &str = "-";
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
const NO_BOARD: &str = "-";
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
const NO_HANDHELD: &str = "-";
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
const NO_HOME: &str = "-";

/// The systems off the home as the helper's argument: their tags with
/// commas, or NO_HOME; and back
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
fn home_arg(off: &[String]) -> String {
    if off.is_empty() { NO_HOME.to_string() } else { off.join(",") }
}
#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
fn home_from_arg(arg: &str) -> Vec<String> {
    if arg == NO_HOME { Vec::new() } else { arg.split(',').map(str::to_string).collect() }
}

/// Linux: pkexec runs this program again as root with `--write`, which asks
/// for the password through the desktop's own prompt.
#[cfg(target_os = "linux")]
#[allow(clippy::too_many_arguments)]
fn run_helper(
    card_id: &str,
    action: Action,
    source: &Path,
    card_bytes: u64,
    closed: &crate::closed::Fetched,
    pico8: Option<&Path>,
    board: Option<&str>,
    handheld: Option<&str>,
    home_off: &[String],
    progress: &mut dyn FnMut(Progress),
    cancel: &AtomicBool,
) -> Result<(), String> {
    use std::io::{BufRead, BufReader};
    use std::process::{Command, Stdio};
    let me = std::env::current_exe().map_err(|e| format!("Finding the installer: {e}"))?;
    let mut child = Command::new("pkexec")
        .arg(&me)
        .args(["--write", action.word(), card_id])
        .arg(source)
        .arg(card_bytes.to_string())
        .arg(pico8.map_or_else(|| std::ffi::OsString::from(NO_PICO8), |p| p.as_os_str().to_owned()))
        .arg(board.unwrap_or(NO_BOARD))
        .arg(handheld.unwrap_or(NO_HANDHELD))
        .arg(home_arg(home_off))
        .args(&closed.files)
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .map_err(|e| format!("Couldn't run pkexec, which asks for the password: {e}"))?;
    let out = child.stdout.take().expect("piped");
    let mut last = None;
    for line in BufReader::new(out).lines().map_while(Result::ok) {
        if cancel.load(Ordering::Relaxed) {
            let _ = child.kill();
            let _ = child.wait();
            return Err("cancelled".into());
        }
        match parse_line(&line) {
            Some(Line::Progress(p)) => progress(p),
            Some(Line::Done(r)) => last = Some(r),
            None => {}
        }
    }
    let status = child.wait().map_err(|e| format!("The helper: {e}"))?;
    match (last, status.code()) {
        (Some(r), _) => r,
        // pkexec's own: 126 the password was dismissed, 127 not authorized
        (None, Some(126)) | (None, Some(127)) => {
            Err("The card wasn't opened: the password was cancelled or not accepted.".into())
        }
        (None, _) => Err("The helper stopped without saying why.".into()),
    }
}

#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
/// The helper's lines: `reading DONE TOTAL` while it reads the image's lists
/// of its closed files, `pico8 DONE TOTAL` while PICO-8 goes into the
/// image's boot partition, `writing DONE TOTAL`, `checking DONE TOTAL`, then
/// `ok` or `error MESSAGE`.
enum Line {
    Progress(Progress),
    Done(Result<(), String>),
}

#[cfg_attr(not(target_os = "linux"), allow(dead_code))]
fn parse_line(line: &str) -> Option<Line> {
    let mut f = line.splitn(3, ' ');
    let word = f.next()?;
    let num = |s: Option<&str>| s.and_then(|x| x.parse::<u64>().ok());
    match word {
        "writing" | "checking" | "pico8" | "reading" => {
            let (done, total) = (num(f.next())?, num(f.next())?);
            Some(Line::Progress(match word {
                "writing" => Progress::Writing { done, total },
                "checking" => Progress::Checking { done, total },
                "reading" => Progress::Reading { done, total },
                _ => Progress::Pico8 { done, total },
            }))
        }
        "ok" => Some(Line::Done(Ok(()))),
        "error" => Some(Line::Done(Err(line["error ".len().min(line.len())..].to_string()))),
        _ => None,
    }
}

/// The helper: `--write update|fresh CARD SOURCE CARD_BYTES
/// PICO8 BOARD HANDHELD HOME [CLOSED...]`, run as root on Linux; PICO8 the
/// player's PICO-8 zip for a card that never started, or `-`, BOARD the
/// R36S's board whose lines go in its r36s-boot.txt (r36s::writes) or a
/// handheld's panel for its own boot file (panels::writes), or `-`,
/// HANDHELD a handheld the image carries, for its brick-boot.txt
/// (carried.rs), or `-`, HOME the tags of the
/// systems an erase leaves off the home, with commas (home.rs), or `-`, and
/// CLOSED the closed files the window fetched and checked. It reads the
/// image's lists of them itself, and checks each against them again.
/// Prints progress at most every few hundred milliseconds.
pub fn helper(args: &[String]) -> i32 {
    let usage = "usage: zyperos-installer --write update|fresh CARD SOURCE CARD_BYTES PICO8|- BOARD|- HANDHELD|- HOME|- [CLOSED...]";
    let (Some(action), Some(card), Some(source), Some(card_bytes), Some(pico8), Some(board), Some(handheld), Some(home)) = (
        args.first().and_then(|a| Action::parse(a)),
        args.get(1),
        args.get(2).map(PathBuf::from),
        args.get(3).and_then(|n| n.parse::<u64>().ok()),
        args.get(4),
        args.get(5).map(String::as_str),
        args.get(6).map(String::as_str),
        args.get(7).map(|a| home_from_arg(a)),
    ) else {
        eprintln!("{usage}");
        return 2;
    };
    let pico8 = (pico8 != NO_PICO8).then(|| PathBuf::from(pico8));
    let board = (board != NO_BOARD).then_some(board);
    if board.is_some_and(|b| !crate::r36s::writes(b) && !crate::panels::writes(b) && b != crate::cards::KEEP) {
        eprintln!("{usage}");
        return 2;
    }
    let handheld = (handheld != NO_HANDHELD).then_some(handheld);
    if handheld.is_some_and(|h| !crate::cards::Device::from_id(h).is_some_and(crate::cards::Device::carried)) {
        eprintln!("{usage}");
        return 2;
    }
    let files: Vec<PathBuf> = args.iter().skip(8).map(PathBuf::from).collect();
    let mut last = std::time::Instant::now();
    let mut last_word = "";
    let mut progress = |p: Progress| {
        let (word, done, total) = match p {
            // The window downloads, and checks a local image, before the
            // helper starts, and copies PICO-8 and PortMaster's file to a
            // started card itself
            Progress::Downloading { .. }
            | Progress::Verifying { .. }
            | Progress::Fetching { .. }
            | Progress::Pico8Check { .. }
            | Progress::PortMaster { .. }
            | Progress::PortMasterCopy { .. }
            | Progress::PortMasterCheck { .. } => return,
            Progress::Reading { done, total } => ("reading", done, total),
            Progress::Pico8 { done, total } => ("pico8", done, total),
            Progress::Writing { done, total } => ("writing", done, total),
            Progress::Checking { done, total } => ("checking", done, total),
        };
        if word != last_word || done == total || last.elapsed().as_millis() >= 200 {
            println!("{word} {done} {total}");
            last = std::time::Instant::now();
            last_word = word;
        }
    };
    let never = AtomicBool::new(false);
    // The list from the image itself, never the window's word: the files the
    // window gives are each checked against it
    let closed = needed_by(&source, &mut |done, total| progress(Progress::Reading { done, total }))
        .map(|list| crate::closed::Fetched { list, files });
    match closed.and_then(|closed| {
        write_here(card, action, &source, card_bytes, &closed, pico8.as_deref(), board, handheld, &home, &mut progress, &never)
    }) {
        Ok(()) => {
            println!("ok");
            0
        }
        Err(e) => {
            println!("error {e}");
            1
        }
    }
}

/// The closed files the image at `source` needs (closed.rs): its own lists,
/// for an image of a device whose images list them (cards::Spec's closed);
/// nothing for any other
fn needed_by(source: &Path, progress: &mut dyn FnMut(u64, u64)) -> Result<Vec<crate::closed::ClosedFile>, String> {
    let device = crate::image::device_of(source).map_err(|e| format!("Reading the image: {e}"))?;
    if !device.is_some_and(|d| d.spec().closed) {
        return Ok(Vec::new());
    }
    crate::closed::of_image(&|| crate::image::open(source), progress, &|| false)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_the_helpers_lines() {
        assert!(matches!(parse_line("writing 10 20"), Some(Line::Progress(Progress::Writing { done: 10, total: 20 }))));
        assert!(matches!(parse_line("checking 20 20"), Some(Line::Progress(Progress::Checking { done: 20, total: 20 }))));
        assert!(matches!(parse_line("pico8 0 2"), Some(Line::Progress(Progress::Pico8 { done: 0, total: 2 }))));
        assert!(matches!(parse_line("ok"), Some(Line::Done(Ok(())))));
        match parse_line("error This card's partitions aren't where") {
            Some(Line::Done(Err(e))) => assert_eq!(e, "This card's partitions aren't where"),
            _ => panic!(),
        }
        assert!(parse_line("something else").is_none());
        assert_eq!(Action::parse("fresh").map(Action::word), Some("fresh"));
        assert_eq!(Action::parse("update").map(Action::word), Some("update"));
    }

    /// The Android app's update (installer-data.json) starts where this one
    /// does for each device, and ends with the same partition
    #[test]
    fn the_android_app_updates_the_same_span() {
        let data = crate::cards::installer_data();
        assert_eq!(data["update_through"], ROOT);
        for (row, d) in data["handhelds"].as_array().unwrap().iter().zip(crate::cards::Device::all()) {
            assert_eq!(row["update_skip"], d.image().spec().boot_loader_at, "{}", d.id());
        }
    }

    #[test]
    fn the_homes_systems_go_to_the_helper_and_back() {
        for off in [vec![], vec!["N64".to_string()], vec!["N64".to_string(), "DC".to_string(), "PRT".to_string()]] {
            assert_eq!(home_from_arg(&home_arg(&off)), off);
        }
        assert_eq!(home_arg(&[]), NO_HOME);
    }
}
