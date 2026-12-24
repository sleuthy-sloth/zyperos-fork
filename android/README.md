# ZyperOS Installer for Android

Puts [ZyperOS](../README.md) on a microSD card from a phone, with a USB card
reader, or updates a card that already has it without touching the games,
saves and settings on it: the [desktop installer](../installer/README.md)'s
steps and checks, with no computer. By [Jason3x](https://github.com/Jason3x),
built on [EtchDroid](https://github.com/EtchDroid/EtchDroid)'s USB writer.

Its screens are in ZyperOS's design ([DESIGN.md](../design/DESIGN.md): Lexend, the
Beard and Salt & Pepper themes, lime for what is on), at the desktop
installer's sizes and with its motion, in the firmware's ten languages
([res/strings/GLOSSARY.md](../res/strings/GLOSSARY.md)).

## Download

Every ZyperOS release on the
[releases page](https://github.com/tarikbc/ZyperOS/releases/latest) carries
the app with the card images and the desktop installer, at ZyperOS's version:
`ZyperOS-Installer-<version>-Android.apk`, with its sum in the release's
`SHA256SUMS`. Open it on the phone and allow the install. It needs Android 6.0
or newer, and a USB card reader: the phone's own card slot can't be written.

## What it does

Its pages are the [desktop installer](../installer/README.md)'s, in the same
order, with its words, its choices and its rules for which page shows when:
the track at the top says where you are, and Back and Next are under each
page.

1. **Handheld:** each one the installers know, its picture to scale with the
   others (the site's own posters), In testing on one no release carries. A
   handheld another's image carries (the TrimUI Brick Pro, on the Brick's)
   gets a line on its card naming it (`brick-boot.txt`); an image older than
   it is refused.
2. **Card:** the USB card readers plugged into the phone, as they come and
   go. Android asks once whether the app may use the one you choose; then the
   card in it is read: its size, the handheld whose ZyperOS is on it (its boot
   partition's name), whether its first start has made the games partition,
   and its name. Where the desktop lists the computer's cards, the phone sees
   a card only through its reader.
3. **What to do:**
   - **Update card**, the default where the card has ZyperOS for this
     handheld (else it says why not): the image is written from its
     bootloader through its system partition only, after the card's own
     partition table and boot partition's name say it is this handheld's
     ZyperOS card (the desktop's `plan_update`). The games partition and the
     table are never written.
   - **Erase and install:** the whole card. Never chosen by itself.
4. **Board** (the R36S): the name printed on its board (the R36S Plus's and
   the R36H's among them), a clone board, or a panel by its name; its lines
   go into the image's `r36s-boot.txt` (the R36H's boards also name it), and
   an image with no overlay for it is refused. Beside a genuine board (Not
   sure too), a rumble motor its owner added, off until chosen, adds the
   motor's line (`zy_board=motor`).
5. **ZyperOS:** the latest release's image for the handheld, downloaded and
   used only when the release's `SHA256SUMS` names it and it is exactly its
   size and its sum; or an image file on the phone, `.img` or `.img.xz`, used
   only when its boot partition says it is ZyperOS for the handheld picked. A
   release candidate's or a test kit's app (`1.1.2-rc.2`, `1.0.6-kit.2`)
   writes its own release's image instead, as the desktop installer of that
   version does: GitHub never makes a pre-release the latest.
6. **Extras:** the desktop's PICO-8 and PortMaster for use without Wi-Fi go
   in the card's games partition, which the app can't write; the page says
   how they go on instead.
7. **Systems** (an erase only): which systems the home shows, all on as they
   ship. The ones turned off go in `zyperos-home.txt` in the image's boot
   partition, which the card's first start reads (the desktop's `home.rs`).
8. **Review:** the card by name and size, each choice with a way back to it,
   what happens to the card, and for an erase a box to tick.

Then the write, with its steps (Download, Write, Read back) and its progress,
and how it ended. The image's boot partition is unpacked on the phone, and
the rest is unpacked from the `.xz` as it is written, so the phone never
holds the whole image. For a handheld on the Brick's system (the TrimUI Brick
and Smart Pro), the GPU and Wi-Fi files ZyperOS can't include are the ones
the image's own system lists (`/usr/share/zyperos/closed/*.list`, read from
the image; the 1.0.6 to 1.1.0 images' table is in the shared data), each
downloaded from where it is published and checked, and put in the boot
partition with the board line and the home's systems. That boot partition is
read back before anything goes on the card, and the whole card is read back
after. When a file can't be had or isn't right, nothing is written.

A ZyperOS handheld's **Flash Drive** is never written: it is only the
ZYPEROS part of the card in the handheld, and the app knows it by what it says
it is (its SCSI inquiry's vendor), as the desktop installer does. After a
write the app keeps the card reader, so the phone doesn't mount the card or
say it is damaged: unplug it and put the card in the handheld.

The app sends nothing about you or your phone: it downloads ZyperOS's
releases from GitHub and the closed files from their publishers.

Not here, the desktop installer has them: Update over Flash Drive, and Add
PICO-8 or PortMaster to a card that has ZyperOS (they write the card's games
partition, which the app can't), the player's PICO-8 on a new card, and the
table written last on a fresh install
with the Brick's GPT fitted to the card. A card's version and what is on it
(its games, songs and audiobooks) are on its games partition too, so the
Card page doesn't say them.

## Updates

The app updates itself, as the desktop installer does on macOS and Windows.
On open it looks at the latest release once; when that release carries a newer
app, a chip in the header, in the version's place, says **Update to** its
version. A tap downloads it, checks it against the release's `SHA256SUMS`,
then checks that it is this app, at that version, signed with the same key as
the copy on the phone:
Android puts an update in place only over an app signed with the same key, so
one that isn't is never handed to it. Then **Install** hands it to Android,
which asks whether to update the app (and, the first time, whether ZyperOS
Installer may install apps: **Install unknown apps** in the phone's
settings), puts it in place and closes the app; open it again for the new
one. Never while a card is being written.

A test build (`assembleDebug`, or a pull request's APK) is signed with a debug
key, so it can't take a release in its place: its chip opens the releases
page, and the release goes on once the test build is uninstalled.

## How it is made

| Where | What |
|---|---|
| `app/src/main/java/com/zyperos/installer/` | The installer: its pages and their rules (`Pages.kt`, the desktop's `app.js`), the card readers, the release download, the image made ready for the card, the image handed to the writer, the Flash Drive check, the reader kept after a write, the app's own update (`SelfUpdate.kt`) |
| `app/src/main/java/com/zyperos/installer/ui/` | The pages, the working and finished screens, in ZyperOS's design |
| `app/src/main/java/com/zyperos/installer/core/` | Plain Java, no Android, held by the unit tests: the update's plan, which release's app is newer (`AppUpdate`), a card's table and labels, the boot partition's FAT edits, the image's closed-file lists (its squashfs), the R36S's board line, the home's systems, the shared data |
| `app/src/main/java/eu/depau/etchdroid/` | EtchDroid's USB writer: the write and the read-back, and its screen, which wears the installer's working and finished screens |
| `app/build.gradle.kts`'s `designRes`, `designAssets` | The font, its license, Zyper on the finished screen, and the handhelds' list and posters, taken at build time from where they are made (`design/fonts`, `res/web/zyper*.svg`, `site/devices.json`, `design/handhelds/models`) into `build/generated`; the app keeps no copy |
| `design/export/android/res/` | The lockup at each density and in each theme, drawn by `design/tools/export.py`; the app's res has the folder too |
| `app/src/main/assets/installer-data.json` | What both installers know of the handhelds, written by `tools/installer-data.py` |
| `app/src/main/res/values*/design.xml`, `ui/Design.kt` | ZyperOS's colors, and the installer's sizes and motion (the desktop page's too), written by `design/tools/designdef.py` |

The handhelds, the R36S's boards, the update's span, the closed files' rules
and the Flash Drive's vendor come from one file, `installer-data.json`, which
`tools/installer-data.py` writes from `config/handhelds`, the device profiles
and the desktop installer's tables. `make check-installer-data` fails when it
is not what the script writes, and the desktop installer's cargo tests hold
the same file to their tables, so a change on one side and not the other
fails. Run `make installer-data` after a handheld, a board or a closed-file
rule changes. The colors are the same, and so are the sizes and the motion's
times and curves (`design/tools/designdef.py`'s INSTALLER table, also the desktop
page's `generated:installer` block): `make design` writes them,
`make check-design` holds them. The font, the lockups and Zyper are not copied
into the app: the build takes them from `design/` and `res/web`. The launcher icons are Zyper's head on lime,
drawn by `sh installer/tools/icons.sh android`.

[docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) has the notes for working on it.

## Building and testing

```sh
./gradlew testDebugUnitTest   # the unit tests, on the JVM
./gradlew assembleDebug       # app/build/outputs/apk/debug/app-debug.apk
```

The unit tests read the repository's own files (the desktop installer's
squashfs fixtures, the R36S's `r36s-boot.txt`), so run them from inside it.
`.github/workflows/android.yml` runs both, and the release build unsigned,
for every pull request that changes the app.

## Releases and signing

`.github/workflows/release.yml` builds the APK for each ZyperOS release, next
to the desktop apps, at the Makefile's `VERSION` (`tools/set-version.sh` sets
the app's `versionName` with it, and the version code follows from it), signs
it with the project's key, checks the APK against that key and the version,
and adds it to the release and its `SHA256SUMS`. Android installs an update
only over an app signed with the same key, so the key never changes: keep
the keystore and its passwords safe, outside the repository. A key is never in
the tree (`.gitignore`).

The key comes from four repository secrets, which only a tag's build reads:

| Secret | What |
|---|---|
| `ANDROID_KEYSTORE_BASE64` | The keystore file, in base64 |
| `ANDROID_KEYSTORE_PASSWORD` | The keystore's password |
| `ANDROID_KEY_ALIAS` | The key's alias in it |
| `ANDROID_KEY_PASSWORD` | The key's password (for a PKCS12 keystore, the keystore's) |

A pull request that changes `release.yml` signs its APK with a throwaway key
made in the run, as the desktop apps' updates are.

## Licenses

The app is under the GNU General Public License, version 3 ([LICENSE](LICENSE),
the repository's text), with ZyperOS's notice and additional terms in
[NOTICE](../NOTICE), except the code it takes from EtchDroid, which stays
under EtchDroid's own GPL-3.0. The name ZyperOS Installer, Zyper and the
ZyperOS logo are trademarks ([TRADEMARK.md](../TRADEMARK.md)).
[THIRD-PARTY.md](THIRD-PARTY.md) names EtchDroid and every library the app is
built with, at its version and license. The GPU and Wi-Fi files for the Brick
and the Smart Pro are not in the app or in ZyperOS: the app downloads them from
their publishers, and their own licenses apply.
