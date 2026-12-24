# ZyperOS Installer

Puts [ZyperOS](../README.md) on a microSD card for the
GKD Pixel 2 or the TrimUI Brick, or updates a card that already has it
without touching the games, music and saves on it. For macOS, Windows and
Linux.

Its window is in ZyperOS's design ([DESIGN.md](../design/DESIGN.md): Lexend, the
Beard and Salt & Pepper themes, Zyper).

## Download

Every ZyperOS release on the
[releases page](https://github.com/tarikbc/ZyperOS/releases/latest), from
1.0.0 on, carries the installer with ZyperOS's card images, at ZyperOS's
version: one for each device the release is for (`config/devices`): the GKD
Pixel 2's and the TrimUI Brick's, and from 1.1.1 the R36S's and the TrimUI
Smart Pro's.

| | |
|---|---|
| **macOS** (Apple Silicon and Intel) | `ZyperOS-Installer-<version>-macOS.zip` |
| **Windows** 10 and 11 | `ZyperOS-Installer-<version>-Windows.exe` |
| **Linux** (Debian, Ubuntu, Mint) | `ZyperOS-Installer-<version>-amd64.deb` |
| **Linux** (Fedora) | `ZyperOS-Installer-<version>-x86_64.rpm` |

The release's other installer files (`-macOS-update.tar.gz`, the `.sig`
files and `latest.json`) are for the installer's own updates.

The first time it opens:

- **macOS:** unzip it and open the app. From 1.1.1 it is signed with a
  Developer ID and notarized by Apple, so macOS opens it after one question.
  Writing a card asks for your password, and macOS asks once to let the
  installer use removable volumes. (An older one, ad-hoc signed, is stopped
  the first time: open *System Settings > Privacy & Security*, scroll down,
  and choose *Open Anyway*.)
- **Windows:** the exe needs nothing installed. If Windows says it protected
  your PC, choose *More info* and *Run anyway*. It asks to run as
  administrator, which writing a card needs.
- **Linux:** install the package, `sudo apt install ./ZyperOS-Installer-*.deb`
  or `sudo dnf install ./ZyperOS-Installer-*.rpm`, and open ZyperOS
  Installer from your apps. Writing a card asks for your password.

## Using it

The window asks one thing at a time, with **Back** and **Next** under it
and the steps at the top: a step done has a tick, and a click on it goes
back there. **Next** stays off until the step has its answer, and the line
beside it says what is missing. A step with nothing to ask for your choices
is left out (the board for every handheld but the R36S, which ZyperOS for
Add, the extras when nothing can go on that card).

1. **Handheld:** each device the newest release has a card image for
   (`ZyperOS-v<version>-<id>.img.xz`), and those this installer's own
   release carries: the GKD Pixel 2 and the TrimUI Brick, and from 1.1.1
   the R36S and the TrimUI Smart Pro. A device with no image there is not
   offered, unless an image file you choose is for it. Before a release
   carries the R36S or the TrimUI Smart Pro, each is offered only for an
   image file that is for it (boot partition `R36SBOOT` or `SMARTBOOT`).
   The TrimUI Brick Pro (TG4040 only, said under its name) has no image of
   its own: the Brick's carries it, and it is offered for a Brick image file
   that has its device tree (`a/brickpro.dtb`). Its card is the Brick's
   image with `zy_handheld=brickpro` in `brick-boot.txt` on the boot
   partition (`src-tauri/src/carried.rs`); a Brick image from before it is
   refused. A card with that line is the Brick Pro's: it names the Brick
   Pro here, and its update is the Brick Pro's, which writes the line again.
   Updated as the Brick's, its boot partition would lose the line and the
   Brick Pro would start with the Brick's keys, so that is refused, read on
   the card itself where its boot partition isn't mounted. A Brick card
   updated as the Brick Pro's becomes one.
   None is chosen at first, unless a card in the computer already
   has ZyperOS: it names its device. An image file dropped on the window on
   this step chooses its device. Each handheld is a card, side by side
   with the others: its picture, to scale with the others as on
   zyperos.com, and its name under it, with *In testing* for one no release
   carries (offered only for an image file). The arrow
   keys go from card to card, and Enter or Space chooses. The chosen card's
   picture becomes its 3D model, with ZyperOS's home on its screen, turning
   slowly: a drag turns it, the pointer over it stops it, and nothing moves
   when the computer asks for reduced motion. Its poster shows until its
   model is ready, and stays when the computer's web view can't draw 3D
   (WebKitGTK on some Linux systems has no WebGL). No other step shows it.
2. **Card:** put the card in. It shows up by itself, with what is on it.
   The only card is chosen by itself; with several, click one. A card with
   its lock switch down is shown, but can't be chosen. Past this step, a
   card taken out stays chosen: put it back, or go back and choose another.
3. **What to do:**
   - **Update card**, a card that already has ZyperOS (or TortOS) for that
     handheld, the default when the card can take it: the system part is
     written, and the games, music, saves and settings stay. Your PICO-8
     and PortMaster's file, if chosen, are copied first, while the ZYPEROS
     partition is still mounted (PortMaster's file is downloaded before
     anything is written). Any other card says why it can't be updated.
   - **Erase and install**, any card, never chosen by itself and in
     warning's color: the card is erased, and ZyperOS goes on. A card has
     no ZYPEROS partition until its first start makes it, so your PICO-8,
     if chosen, goes in `pico8/` on the image's boot partition, on its way
     to the card, and the first start moves it to `Bios/PICO-8`. An update
     of a card that never started does the same. When the boot partition
     has no room for it, the installer says so and writes nothing.
   - **Add PICO-8 or PortMaster** (**Add PICO-8** for a handheld that runs
     no ports), on a card that has started in the handheld: your PICO-8
     and PortMaster's file only, copied to its ZYPEROS partition. No system
     is written, and no password is asked.
4. **Board** (the R36S only, when a system is written): the name printed
   on the board, under the back cover, for the panel its card drives: the
   most common boards first (R36S-V12, V21, V22, V30), then the others,
   then each panel by its own name. Each board's panel is the one its stock
   device tree has (dArkOSen-R36S's trees, `src-tauri/src/r36s.rs` says how
   each was read). The installer puts `zy_panel=<panel>` in `r36s-boot.txt`
   on the image's boot partition on its way to the card, reads it back
   there, and the card is read back whole after the write, as always. *Not
   sure*, chosen at first, writes nothing: the card drives panel 4, its own
   default. If the screen stays black, pick another board and install again
   (or edit `r36s-boot.txt` on a computer, as the file says).
5. **ZyperOS** (when a system is written): the latest release, downloaded
   from GitHub and checked against the release's `SHA256SUMS`; or an image
   file on your computer (`ZyperOS-v<version>-<device>.img.xz`, or a plain
   `.img`). Choose one, or drop it on the window. A file with a `SHA256SUMS`
   beside it that names it, as `make release` in plastron leaves them, is
   checked against it first. An image that isn't ZyperOS's is refused; one
   for another handheld says which, and **Next** waits for the right file
   or another handheld.
6. **Extras**, both optional (**Next** skips them; for Add, choose at least
   one):
   - **Your PICO-8**: the "PICO-8 for Raspberry Pi" zip you bought from
     Lexaloffle (`pico-8_<version>_raspi.zip`). Choose it, or drop it on the
     window. The installer never downloads PICO-8, and keeps no copy of it:
     it reads the zip on this computer, checks that it is the Raspberry Pi
     build (it has `pico8_64`, the 64-bit ARM build the handheld runs), and
     copies `pico8_64`, `pico8.dat`, the zip's `license.txt` and a
     `version.txt` to this card only, in `Bios/PICO-8` on its ZYPEROS
     partition. The zips for Windows, Mac and Linux on a PC are refused, as
     are those too old to have `pico8_64`, and versions 0.2.5d and 0.2.5e,
     whose `pico8_64` shows a black screen on the handheld; the row says
     which, and **Next** waits until the zip is removed or another is
     chosen. Each file is written to a temporary name, read back and
     compared with the zip's, then renamed into place.
   - **PortMaster for use without Wi-Fi** (only for a handheld that runs
     ports, the GKD Pixel 2 and the TrimUI Brick, on an update or Add of a
     card that has started; off until you click it): PortMaster's own full
     installer, `Install.Full.PortMaster.sh` from the latest release of
     [PortMaster-GUI](https://github.com/PortsMaster/PortMaster-GUI/releases/latest),
     about 664 MB: PortMaster and the runtimes most ports need. The row
     says its version and size. It goes in `Roms/Ports/PortMaster-offline`
     on the card's ZYPEROS partition, where the handheld's **Install** on
     PortMaster's page takes it with no network (docs/guide.md, "PortMaster
     without Wi-Fi"). The installer downloads it once into its own cache
     folder (a download cut off goes on from where it stopped the next
     time), checks it against the size and the SHA-256 GitHub keeps for it
     and against the size its own header gives, keeps it there for the next
     card (the next PortMaster release replaces it), then copies it to the
     card under a temporary name, reads it back and compares, and renames
     it into place. It is never run, here or on the handheld. A card that
     never started has no ZYPEROS partition yet, and the file is far too big
     for the boot partition PICO-8 rides in, so on **Erase and install** the
     step says instead: start the card in the handheld once, then put it
     back and choose **Add PICO-8 or PortMaster**. The finished page says it
     again. `src-tauri/src/portmaster.rs` has the rest.
7. **Systems** (**Erase and install** only): which systems the home
   shows, a box each in the home's order (`config/systems.cfg`), the
   systems first and the engines and apps (Doom, J2ME, ScummVM, OpenBOR,
   PICO-8, TIC-80, Ports) after them, each group with **All** and
   **None**. All are on, as a card ships, and **Next** keeps them; at least
   one stays on. Ports shows only for a handheld that runs ports. A PICO-8
   zip chosen in Extras turns PICO-8 on, and its box says so. Nothing is
   left off the card: a system turned off only leaves the home, its games
   still start from Favorites and Recents, and MENU > Display > Home
   Systems turns it on again. The installer puts the tags turned off in
   `zyperos-home.txt` on the image's boot partition on its way to the card
   (`hidden=N64,DC`), reads it back, and the card's first start sets Home
   Systems from it (`src-tauri/src/home.rs`). With every system on there
   is no file.
8. **Review:** the card by name, what is on it, its disk and its size;
   each choice with **Change**, back to its step; and what happens to the
   card. **Erase and install** has the card's name and size in a box to
   tick, and its button is in warning's color, off until the box is
   ticked. The button starts the write.

**The Brick's graphics and Wi-Fi files.** The Brick (and the Smart Pro,
which runs its system) needs closed files for its graphics and its Wi-Fi
and Bluetooth: Imagination's PowerVR driver and GPU firmware, and XRadio's
firmware, which come with its chip and which ZyperOS does not pass on. The
image says which: its system's own lists, `/usr/share/zyperos/closed/*.list`,
which the handheld checks the card against at every start. So for a card of
a handheld whose images list them (its row's `closed` in
`src-tauri/src/cards.rs`, which a test holds to its image's build), Install
and Update first read those lists out of the image itself
(the system partition is a squashfs; `squashfs.rs` reads just the lists,
which takes the image's decompression once, a few seconds), then get each
file they name from where they say it is published, check it against
their size and SHA-256, and put it only on that card, in `closed/` on its
boot partition, under the name the list gives it. An image whose lists
name other files than this installer's release did gets its own, so an
installer never writes a card its image can't start; an image from before
the lists (1.0.5 and older) carries its own copies and gets none. Images
from 1.0.6 to 1.1.0 list only each file's size and name: for those the
installer knows the sum and URL they were built against (Creality's Sonic
Pad SDK on GitHub, at commit 7f37a7f). From 1.1.1 on, each line has its
sum and URL too (the Wi-Fi firmware itself is TrimUI's own, which Knulli
carries on GitHub, at commit 7dabcbb). System Update never writes over a
file: when a new system needs other bytes, it fetches them from the same
place, under their own name, before it switches (docs/updates.md, "Closed
files"). They are fetched before anything is written: when one can't be
had, the installer says which and why, and writes nothing. A copy is kept
on the computer, so the next card needs no download. On Linux, where the
write runs as root through `pkexec`, the helper reads the lists from the
image again itself and checks each file against them.

Everything written is read back and compared. When it's done, the card is
ejected, ready to go in the handheld, and **Done** goes to the Card step for
the next card. When a write stops or fails, the page says what is on the
card now, and **Back** goes to the review with every choice as it was.

### What it never writes

- Only removable media is listed: an SD card in a reader (the Mac's built-in
  reader included) or a flash drive. Fixed disks are never offered, external
  ones included.
- The disk the computer runs from is never offered, removable or not: a Mac
  or a PC started from a USB drive, a Linux live stick.
- Just before the disk is opened, the card is looked for again: it must be
  the one confirmed, at the size confirmed. A card swapped in the same reader
  meanwhile is refused.
- A card with its lock switch down is shown, but can't be chosen.
- A handheld's Flash Drive is never written an image. It is only the
  ZYPEROS part of the card in the handheld, shared as a disk of its own with
  no partition table and no system around it, so a card image written there
  would land inside ZYPEROS and the card would no longer start. The
  installer knows it by what the drive says it is (its vendor, ZyperOS, the
  same from every ZyperOS that has Flash Drive), not by what is on it. An
  update, an erase or Add asked of it is refused before anything is opened.
- A Flash Drive whose handheld says what it is (its `.zyperos-handheld`,
  from a ZyperOS with Update over Flash Drive) can be chosen for one thing:
  **Update over Flash Drive**. The installer puts the release the handheld
  takes on its Update Channel in one folder on its card, each file checked
  against the release's SHA256SUMS, and ejects it; the handheld installs it
  from MENU > System Update, after checking the list's signature and every
  file itself ([docs/updates.md](../docs/updates.md#over-flash-drive)).
  Nothing else on the card is written, and no password is asked. A Flash
  Drive with no note (an older ZyperOS), or whose handheld takes no update,
  is shown with why, and says to put the card in a card reader.

### Its own updates

When it opens, the installer looks for a newer version of itself. If one is
out, a chip in the window's header says so:

- **macOS and Windows:** *Update to 1.0.7* downloads the new installer and
  checks its signature against the key this one carries; then *Restart to
  update* puts it in this one's place and opens it. Nothing downloads before
  the click, it never restarts by itself, and never while a card is being
  written: the chip waits for the write to end. The new one opens with no
  first-time question from macOS, as the installer downloaded it itself. On
  Windows the exe keeps its name, so shortcuts still work. A Mac app in a
  folder your account can't write to asks for an administrator's password.
- **Linux:** *Installer 1.0.7 is out* opens the releases page: update the
  package as you installed it.
- An update that didn't work says so, and its click opens the releases page.

A Mac app opened straight from Downloads runs from a read-only copy macOS
makes of it, even after *Open Anyway*: the update replaces the app in
Downloads and opens that one, and from then on macOS runs it where it is.

Installers up to 1.0.5 can't update themselves: their chip opens the releases
page.

### How each system writes

- **macOS:** the card's volumes are unmounted, and its raw disk is opened
  through `authopen`, Apple's tool for this: it asks for the password and
  hands the open disk back, so the installer never runs as root.
- **Windows:** the installer runs as administrator (its manifest asks UAC),
  and every volume on the card is locked or dismounted first.
- **Linux:** the window never runs as root: it runs itself again through
  `pkexec` (polkit asks for the password), in a helper mode with no window
  that writes the card and reports its progress.

## Building

Everything is built on a Mac: the macOS app natively, the Windows exe and the
Linux packages in Docker.

1. Install Rust with rustup, add the Intel target for the macOS app
   (`rustup target add x86_64-apple-darwin`), and either install the Tauri CLI
   (`cargo install tauri-cli --version "^2"`) or have Node, for
   `npx @tauri-apps/cli@2`.
2. Run `tools/release.sh` in this folder. It checks the page against
   ZyperOS's design (`tools/check-design.sh`: the colors against
   `res/web/app.css`, and every file the page takes from the rest of the
   repository there), copies those files into `ui/` (`tools/design-files.py`),
   checks that
   `THIRD-PARTY.md` is the list `tools/third-party-list.py` makes now and is
   committed, runs the tests, then builds all four files into `dist/<version>/` with their
   `SHA256SUMS`. Nothing is published. The first run takes a while: it
   builds the Linux image from `tools/linux.Dockerfile` and fetches the
   Windows SDK for `cargo-xwin`.

The installer is released with ZyperOS, at ZyperOS's version
(`tools/set-version.sh` at the top sets both): `make release PUBLISH=1` makes
the release with the card image, and GitHub builds these four files for it
on the tag (`.github/workflows/release.yml`; see
[docs/releases](../docs/releases/README.md)). GitHub also builds the Linux
packages and the Windows exe, with the tests, for every pull request that
changes this folder (`.github/workflows/installer.yml`).

For a quick look while working:

```bash
cd src-tauri && cargo test
```

```bash
cd src-tauri && npx --yes @tauri-apps/cli@2 dev
```

The page takes some of its files from the rest of the repository, so each
one is kept in one place: Lexend from `design/fonts` (`ui/fonts`), Zyper and
the lettering from `res/web` (`ui/zyper*.svg`, `ui/mark*.svg`), and the
handhelds' 3D models, the site's own files, so the page and zyperos.com show
the same handhelds: the renderer `site/pixel2.js`, the list that frames and
lights each one (`site/devices.json`), each one's model and poster (WebP) in
`design/handhelds/models`, and the ZyperOS screen the site puts on it
(`res/readme/<captures>/systems.png`), in `ui/3d` with the site's layout, for
the handhelds `ui/app.js` knows. `tools/design-files.py` copies them into
`ui/` before every build: Tauri runs it before `tauri dev` and `tauri build`
(`src-tauri/tauri.conf.json`), and `tools/release.sh` before its Docker
builds, which see only this folder. None of them is in git. Before a
plain `cargo build`, which runs no hook, run `python3 tools/design-files.py`
here. three.js,
which draws the models, is in `ui/vendor/three`: the files `site/pixel2.js`
imports, put there by `tools/design-files.py --three <npm's node_modules/three>`,
and found through the import map in `ui/index.html` (the CSP lets the page
load nothing from elsewhere; Tauri adds the map's hash to it).

`ZYPEROS_IMAGE` (Pixel 2), `ZYPEROS_BRICK_IMAGE` (Brick),
`ZYPEROS_SMARTPRO_IMAGE` (Smart Pro), `ZYPEROS_R36S_IMAGE` (R36S),
`ZYPEROS_G350_IMAGE` (G350) and `ZYPEROS_SMARTPROS_IMAGE` (Smart Pro S) name a local
image the release row uses in place of a download, for trying a build before
it is published; its device is offered even when the release has no image
for it. The page also opens in a plain browser, on made-up cards and a
made-up write, to look at the design: serve `ui/` and open it (add
`?r36s` for an image file that is the R36S's, which shows its board choice,
`?image=brickpro` for a Brick image file that carries the TrimUI Brick Pro,
`?release` for a release to download, the Pixel 2's only, `&brick` for the
Brick's too, `?nocard` for no card, and
`?update=available` for a newer installer to update to; `downloading`,
`ready`, `installing`, `failed` and `page` show the chip's other states;
`?zip=windows` makes the PICO-8 row's Choose take a zip it refuses;
`?pm=offline` makes PortMaster's row find no GitHub; `?more` adds a started
Brick card with PICO-8 and PortMaster's file, a new R36S card, a Pixel 2
card whose games partition isn't mounted and a locked card; `?image=bad`
makes the image file one it refuses, `?image=smartpro` the TrimUI Smart
Pro's, with no `SHA256SUMS` beside it; `?fail=get` stops the write with a
failed download, `?fail=write` partway through the write; `?no3d` is a web
view with no WebGL, which shows each handheld's poster in place of its
model).

### The installer's own updates

Tauri's updater ([tauri-plugin-updater](https://v2.tauri.app/plugin/updater/))
does the looking, the download and the signature check (`src/selfupdate.rs`):

- It reads `https://github.com/tarikbc/ZyperOS/releases/latest/download/latest.json`
  (`plugins.updater` in `src-tauri/tauri.conf.json`). Each release carries
  one, written by `tools/latest-json.py` in `.github/workflows/release.yml`:
  the macOS app as `ZyperOS-Installer-<version>-macOS-update.tar.gz` for both
  kinds of Mac, and the Windows exe itself, each with its signature. No Linux
  entry. When the latest release has none, or the look fails, the
  installer asks GitHub's releases list instead (`src/release.rs`), and the
  chip opens the releases page.
- The files are signed with the updater key, a minisign key that `tauri
  signer` makes. Its public half is `plugins.updater.pubkey`; the signature
  must also name the version `latest.json` announces (`requireSignedVersion`),
  so an older release can't be passed off as a newer one.
- macOS: the updater's own install swaps the new app in for the old one. An
  app macOS runs translocated (from a read-only copy, as it runs a download
  opened where it was saved) has the original replaced instead, found as
  that copy's mount source (`statfs`), and the original opened.
  Windows: the updater only installs Windows installers, and this exe is
  portable, so the installer renames itself to `<name>.old`, puts the new exe
  in its place, starts it, and the new one removes the `.old` file.

`tools/try-selfupdate.sh` tries it end to end on a Mac, with nothing
published: two debug builds signed with a throwaway key, a `latest.json` on
`127.0.0.1`, and the old app updating itself three times: as it is, marked
as a download the user allowed and moved, and marked as one allowed but left
where it was saved (which macOS translocates). Each time it must open again
as the new one, where the user has it, with no quarantine mark. Debug builds update with no click when
`ZYPEROS_INSTALLER_SELFUPDATE_TEST` names a file to log the steps to.

#### The updater key

The private key is on the Mac that makes releases, in
`~/.config/zyperos/installer-updater.key` (no password; never in the
repository), and in the repository's `INSTALLER_UPDATER_KEY` secret, which
only a release tag's build reads (a pull request signs with a throwaway key):

```bash
gh secret set INSTALLER_UPDATER_KEY --repo tarikbc/ZyperOS < ~/.config/zyperos/installer-updater.key
```

A release whose files don't check out against `plugins.updater.pubkey` stops
before anything is uploaded. Keep a copy of the key somewhere safe. If it is
ever lost or leaked, make a new one
(`npx --yes @tauri-apps/cli@2 signer generate --ci -p "" -w <file>`), put its
`.pub` file's text in `plugins.updater.pubkey`, and set the secret again: the
installers already out there refuse the next release's files, so for that one
update their chip opens the releases page, and from then on they use the new
key.

### Signing on macOS

A release tag's macOS app is signed with the Developer ID of PARLUNO LTDA
(team `59CR35D456`) and notarized by Apple (`.github/workflows/release.yml`).
A pull request's or a branch's build, and one made here with
`tools/release.sh`, is ad-hoc signed as before.

Why it matters beyond Gatekeeper: macOS keeps the "access files on a
removable volume" answer against the app's signature. An ad-hoc signature
changes with every build, so each new installer asked again, and an answer
kept for an older build made macOS ask over and over while a card was
written. A Developer ID signature stays the same across versions, so the
answer is kept.

The files are on the Mac that makes releases, in a signing folder
outside the repository (never in it): `devid.p12` (the
certificate and its key), `p12-password.txt`, and `AuthKey_<id>.p8`, an App
Store Connect API key with the Developer role, for the notary service. Keep a
copy of them somewhere safe. They go into five secrets, which only a release
tag's build reads:

```bash
S=/path/to/signing
base64 -i $S/devid.p12 | tr -d '\n' | gh secret set APPLE_CERTIFICATE --repo tarikbc/ZyperOS
gh secret set APPLE_CERTIFICATE_PASSWORD --repo tarikbc/ZyperOS < $S/p12-password.txt
gh secret set APPLE_API_KEY_P8 --repo tarikbc/ZyperOS < $S/AuthKey_<id>.p8
gh secret set APPLE_API_KEY_ID --repo tarikbc/ZyperOS --body <id>
gh secret set APPLE_API_ISSUER --repo tarikbc/ZyperOS --body <issuer id>
```

The issuer id is on App Store Connect's *Users and Access > Integrations >
App Store Connect API* page. A tag's build with any of them missing stops
before it builds, and a tag's app that is not signed by that team, not
accepted by Gatekeeper or not stapled stops before anything is uploaded.

If the certificate or the API key ever leaks, revoke it (the certificate in
*Certificates, Identifiers & Profiles*, the key on the API page), make a new
one, and set the secrets again. The certificate expires on 2027-12-30: make
a new one before then (a certificate signing request from a new key with
`openssl req`, then *Developer ID Application* on the portal).

## Thanks

The disk writer, the card listing and the way each system opens a disk
started in Eric Reinsmidt's
[TortOS Installer](https://github.com/ericreinsmidt/TortOS-Installer), whose
history this folder keeps (a subtree, as `diatom/` is). Thank you, Eric.

## License

ZyperOS Installer is under the GNU General Public License, version 3
(`LICENSE`), with the additional terms in the repository's `NOTICE`. The name
and Zyper are trademarks; see the repository's `TRADEMARK.md`. It started from TortOS Installer by
Eric Reinsmidt, in its MIT-licensed versions; that code keeps his MIT notice,
in the repository's `LICENSES/MIT-TortOS-Installer.txt`.

The fonts in `ui/fonts` are Lexend, from `design/fonts`, under the SIL Open
Font License (`design/fonts/OFL.txt`). three.js, in `ui/vendor/three`, is under the MIT
license (`ui/vendor/three/LICENSE`).

What the apps are built from is listed in [THIRD-PARTY.md](THIRD-PARTY.md):
every Rust crate compiled into them, with its license, its repository and
which apps carry it, and Tauri, the system web views, the fonts and
three.js.
`tools/third-party-list.py` makes it from `src-tauri/Cargo.lock` and the font
files; never edit it by hand. After changing a dependency, make it again with
`python3 tools/third-party-list.py` in this folder and commit it:
`tools/release.sh` stops when it is out of date.
