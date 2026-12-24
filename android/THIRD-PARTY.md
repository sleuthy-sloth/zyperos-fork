# What ZyperOS Installer for Android is built from

The app's own code and what it carries from others, each at the version
`gradle/libs.versions.toml` and `app/build.gradle.kts` name, with its
license. Update this file with them.

## The app's own code

ZyperOS Installer for Android is by Jason3x, for ZyperOS. It is under the
GNU General Public License, version 3, in [`LICENSE`](LICENSE) (the
repository's text), with ZyperOS's notice and the additional terms under
section 7 in the repository's [`NOTICE`](../NOTICE), and the name and Zyper
kept as trademarks in [`TRADEMARK.md`](../TRADEMARK.md):

> ZyperOS: Copyright (C) 2026 Tarik Caramanico

Its icons and lockup (`app/src/main/res/mipmap-*/`,
`drawable-nodpi/ic_launcher_*.png`, and `zyper_lockup.png` and
`zyper_lockup_small.png` in `design/export/android/res/drawable-*/`) are Zyper and the ZyperOS lockup,
marks `NOTICE` keeps.

## EtchDroid

The app's USB writer and its screens (the card reader, the check before the
write, the write and the read-back) are EtchDroid's, changed:
`app/src/main/java/eu/depau/etchdroid/`, with the resources that came with
it (its `strings.xml` in each language, its drawables, its animation
`res/raw/animated_check.json`).

- **Source:** <https://github.com/EtchDroid/EtchDroid>
- **Copyright:** Davide Depau and the EtchDroid contributors
- **License:** GNU General Public License, version 3. EtchDroid's code stays
  under it alone, without ZyperOS's additional terms (`NOTICE`, "Other
  licenses in this repository").

Its `massstorage/EtchDroidUsbMassStorageDevice.kt` is libaums's
`UsbMassStorageDevice`, changed: Copyright 2014-2019 magnusja, under the
Apache License 2.0, with its notice in the file.

## Libraries in the app

| Library | Version | License | Source |
|---|---|---|---|
| libaums (USB mass storage) | JitPack `com.github.magnusja:libaums:d85e48c6ea24` | Apache License 2.0 | <https://github.com/magnusja/libaums> |
| libusb, in libaums's `libusbcommunication` | as that commit builds it | GNU Lesser General Public License 2.1 or later | <https://github.com/libusb/libusb> |
| XZ for Java | 1.10 (`org.tukaani:xz`) | BSD Zero Clause License (0BSD) | <https://tukaani.org/xz/java.html> |
| AndroidX Activity Compose | 1.13.0 | Apache License 2.0 | <https://developer.android.com/jetpack/androidx> |
| AndroidX Core KTX | 1.18.0 | Apache License 2.0 | same |
| AndroidX Lifecycle (runtime-ktx, service) | 2.10.0 | Apache License 2.0 | same |
| AndroidX LocalBroadcastManager | 1.1.0 | Apache License 2.0 | same |
| Jetpack Compose (ui, ui-graphics, tooling preview, material icons extended) | BOM 2026.06.00 | Apache License 2.0 | same |
| Compose Material 3 | 1.4.0 | Apache License 2.0 | same |
| Material Components for Android | 1.14.0 | Apache License 2.0 | <https://github.com/material-components/material-components-android> |
| Kotlin standard library, and kotlinx.coroutines through AndroidX | Kotlin 2.4.21 | Apache License 2.0 | <https://github.com/JetBrains/kotlin> |

## The font

Lexend, ZyperOS's font (`design/fonts/menu.ttf` and `title.ttf`, as
`res/font/lexend_regular.ttf` and `lexend_semibold.ttf` in the app), under the
SIL Open Font License 1.1, its text `design/fonts/OFL.txt` (the app's
`assets/licenses/OFL-Lexend.txt`).

## Only for building and testing, not in the app

Gradle 9.3.1 and the Android Gradle Plugin 9.1.0 (Apache License 2.0), the
Kotlin compiler and its Compose and Parcelize plugins (Apache License 2.0),
JUnit 4.13.2 (Eclipse Public License 1.0) for the unit tests, and AndroidX
Test (Apache License 2.0) for the device tests.

## Not in the app

The TrimUI Brick's and Smart Pro's GPU and Wi-Fi files are not in the app or
in ZyperOS. The app downloads each from where it is published, as the image's
own lists say, checks it, and puts it on the card; their own licenses apply.
