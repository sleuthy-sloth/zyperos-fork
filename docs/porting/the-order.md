# The order of a port

The steps of a port in the order they are done, with what proves each one and whether a computer can prove it. The detail of each step is in [Adding a handheld](../porting.md), the long guide: this page is its map.

## The steps

| Step | It is done when | What proves it |
|---|---|---|
| [Pick what to copy](../porting.md#pick-the-device-to-copy), and [the rule for device code](../porting.md#the-rule-for-device-code) | You know which board and which platform code yours starts from. | **On a computer.** `make check-devices` fails a device's name in shared code. |
| [1. Boot, display, input](../porting.md#1-boot-display-input) | The card starts, the screen shows the launcher, and every key reaches it. | **On the handheld.** The screen, the keys and the log come back from a first card. |
| [The kernel, its device tree and the radios](../porting.md#the-kernel-its-device-tree-and-the-radios) | The kernel starts with the handheld's own tree, and Wi-Fi and Bluetooth have their drivers. | **On both.** `make check-kernel-config` fails a change by hand to the kernel's settings. |
| [The boot loader](../porting.md#the-boot-loader) | A loader that is in the repository starts the card. | **On the handheld.** No check: the card starts, or it does not. |
| [2. The device profile](../porting.md#2-the-device-profile) | Every fact of the handheld is data in its profile, each with its source. | **On a computer, with values from the handheld.** `make check-devices`, and a picture of any screen as your handheld. |
| [3. Diatom](../porting.md#3-diatom) | A game has its picture, its sound and the buttons. | **On a computer.** Diatom's own checks. |
| [4. Audio, power, battery, charging](../porting.md#4-audio-power-battery-charging) | The volume, the brightness, the battery's level, charging and a safe power off are right. | **On both.** `make check-battempty`, `make check-pwron`, and each one tried on a unit. |
| [5. The 3D model and the drawing](../porting.md#5-the-3d-model-and-the-drawing) | The tutorial and the site show your handheld, to its measures. | **On a computer.** `make check-model`, and the drawing with no button out of its box. |
| [6. Controls, tutorial chords, glyphs](../porting.md#6-controls-tutorial-chords-glyphs) | Nothing to write: the screens draw from the profile. You look at them. | **On a computer.** `make check-controls` and `make check-tour-chords`. |
| [7. Strings and shots](../porting.md#7-strings-and-shots) | Every text fits on your handheld's screen, in every language. | **On a computer.** `make check-i18n-shots`. It is a heavy check. |
| [8. The installer](../porting.md#8-the-installer) | ZyperOS Installer lists the handheld and writes its card. | **On a computer.** `make check-installer-data`, and the installer's own tests. |
| [9. The site and the README](../porting.md#9-the-site-and-the-readme) | The handheld has its entry on the site, its line in the README and its page in `docs/devices/`. | **On a computer.** `make check-site-devices`. |
| [10. Release and test cards](../porting.md#10-release-and-test-cards) | Testers have a card, and their results are on the handheld's page. | **On the handheld.** A tester passed it on a real unit. |
| [11. The checks](../porting.md#11-the-checks) | Every check that goes over the handhelds passes with yours in the list. | **On a computer.** `make check-handhelds`. |

[The start's time](../porting.md#the-starts-time) is not needed for a first card. A release starts as fast as its handheld can, and that is measured on a unit, one change at a time.

## What needs a handheld in someone's hands

No computer stands in for these. Each one waits until a person holds the handheld, presses, listens and looks:

| What | Why only a unit says it |
|---|---|
| The first card: the screen lights, the keys answer, the log comes back | Nothing else starts the handheld's own kernel on its own board. |
| The boot loader | It runs before anything that could tell you what went wrong. |
| Wi-Fi and Bluetooth | The driver loads on a computer's word; the radio answers only on the board. |
| Each step of the volume, by ear, from the speaker and from the headphones | The numbers are set so that it sounds right. |
| The battery's level, charging, and the power button | A wrong value here can hurt a battery or lose a save. Each is tried on a unit before the profile names it. |
| The time of a start | It is measured on a unit, one change at a time, over several restarts. |
| The measures of the case, the glass and the buttons | They are taken with calipers and photos of a real one. |
| A game at full speed | A computer's processor says nothing about the handheld's. |

The person does not have to be you. A tester who has the handheld writes a test card, tries it, and sends back the log: [10. Release and test cards](../porting.md#10-release-and-test-cards) says where the log is on the card. So a port can go far on one person's code and another person's hands.

A feature is on in the profile when it was tried on a unit, not before.

## What a computer can show

Much of a port is done before its hardware answers.

- **Desk mode and the Simulator draw your handheld** once its id is in `config/handhelds` and it has a profile: its screen's size, its buttons, its drawing, every menu. [Start here](../contributing/start-here.md) gets desk mode running.
- **The checks run on a computer.** They read the profile, the build's facts, the model and the card's scripts.
- **The virtual machine is the GKD Pixel 2 alone.** It does not start another handheld's system.

So the first card is the first proof that only the handheld gives: a screen, keys and a log. Until then, a value from the stock firmware is a fact with a source, and a value nobody tried is marked as untried.

## In parts

A port does not have to be one pull request. It can come as the board and a first test card, then the profile and the input, then Diatom, then the drawing, each part with its checks green. [What makes a port mergeable](../porting.md#what-makes-a-port-mergeable) says what each part needs.

## What comes next

- [One handheld, file by file](one-handheld.md): the files these steps write, for a handheld that is done.
- [Is the port whole?](whole.md): the checks, and the rule on features.
