# Is the port whole?

How you know that a port is done: the checks that go over every handheld, what only a real unit can say, the rule on features, and what a pull request needs to merge.

## The checks

```sh title="Terminal"
make check-handhelds
make preflight
```

`make check-handhelds` runs every check that reads `config/handhelds` or goes over the handhelds. With your id in that list, each of them now reads your files too. `make preflight` is the quick checks and every check that reads what you changed. A port is ready once both pass on main with it merged.

What the main ones hold:

| Check | What it holds for your handheld |
|---|---|
| `make check-devices` | The profile is whole: a name, its folders, a screen with the glass's size, each control one time. No shared file names a handheld. |
| `make check-platform-hooks` | Its platform code has every function that shared code calls, and no stray one. |
| `make check-model` | Its drawing has every key one time, each inside its box. |
| `make check-devicegen` | The files made from the build's facts are fresh, and `config/handhelds` agrees with every other list of handhelds. |
| `make check-plastron-flavors` | The image's facts name what is there: its Buildroot settings and its kernel settings. |
| `make check-installer-data` | The Android installer's data is what the installer's tables and the profiles say. |
| `make check-site-devices` | The site builds and shows the handheld. |

On Linux, `make check-device-compile` also checks that each handheld's code compiles.

[11. The checks](../porting.md#11-the-checks) lists every one with what it holds.

**Some checks keep a row of facts for each handheld,** and fail a handheld that has no row. That is on purpose: a new handheld does not pass by being unknown. The check's message names the table and the row to add.

## What only the handheld says

A check reads files. These need a unit, and a port says for each whether it was tried:

- the card starts, and how long the start takes,
- each key and each stick,
- the sound from the speaker and from the headphones, at each step of the volume,
- the battery's level against a meter, charging, and a power off that is safe,
- Wi-Fi and Bluetooth,
- a game at full speed.

Testers get these with a test card: one image, made to try the port on one handheld. [10. Release and test cards](../porting.md#10-release-and-test-cards) has the command, and [Test a build](../contributing/test-a-build.md) is the tester's side. Their results go on the handheld's page in `docs/devices/`, in the table of what was tried on a real unit.

## Every feature, on every handheld

A port aims at all of ZyperOS. Whoever picks up your handheld should get every feature that the others have.

**Only the hardware closes a feature.** A handheld with no rumble motor has no rumble, and its profile says so. A feature that is off for any other reason is work that is not finished: its line in the profile says what it waits for, and the pull request names it.

A feature is on in the profile when it was tried on a unit, not before. An open feature does not hold a port back, as long as it is named.

## What a pull request needs

[What makes a port mergeable](../porting.md#what-makes-a-port-mergeable) has the whole list. In short:

- **The root cause, not a workaround.** A guessed value is a workaround.
- **Device code in the handheld's own files.** `make check-devices` passes.
- **A source for every hardware fact,** and "untried" on what no unit has shown.
- **No new closed file without saying so first.** Closed libraries are never in the image.
- **Licenses.** Each file has its SPDX line, and what you bring in is in the list of third-party licenses.
- **A test card,** and its results on the handheld's page.
- **Every section of the pull request's text,** as [Contributing to ZyperOS](../../CONTRIBUTING.md) asks.

## After the merge

A new handheld is tested with a test kit before it joins `config/devices`: a pre-release with an installer of its own. It joins the releases with the first release that carries it, and stays. [docs/releases/README.md](../releases/README.md) says how each is made.
