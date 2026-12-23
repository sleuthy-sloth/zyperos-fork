# Contributing to ZyperOS

Thank you for helping. ZyperOS runs on handhelds people rely on, so every
change aims at a correct system, not one that only seems to work.

## Root cause, not workarounds

Every fix goes at the root cause, done the way the platform does it.

1. **Prove the cause first.** A log line, a measurement, a trace or the code
   path that shows what goes wrong. Say whether it is proven or only likely.
2. **Look at how others do it.** Upstream Linux and its drivers, the
   handheld's stock firmware, and the other firmwares for it (NextUI, MinUI,
   Knulli, ROCKNIX, muOS). Copy the proper mechanism, not a guess.
3. **Fix that cause.** One owner for each job, the right order of events,
   the right version of a driver or firmware.

These are workarounds. They are not accepted as fixes:

- a sleep, a delay or a grace period that only makes a race rarer
- a retry loop around something that should not fail
- a watch that restarts a stuck service, driver or device
- an error that is caught and ignored
- a clock, a limit or a size lowered by guess
- a device name in a shared condition (device behavior lives in its own
  files behind shared hooks; `make check-devices` runs devices-lint)
- a check, a test or a warning turned off to make a change pass

If the proper fix is not possible yet (no source, no hardware to test on),
say so in the pull request: what the workaround is, why the proper fix has to
wait, and what the proper fix is. A workaround is merged only with the
maintainer's explicit OK, and it is named as one in its title.

## Pull requests

Every change starts as an item on the [ZyperOS Board](https://zyperos.com/board),
so everyone can see what is being worked on and nobody builds the same thing
twice. Post one first when there is none, claim it, and put its line in the
pull request's description, on a line of its own: "Fixes
zyperos.com/board/123" when the pull request does the whole item, "Part of
zyperos.com/board/123" when it does a part. The item then shows the pull
request, and it moves on its own when the pull request merges and ships. A
check (Board item) waits for that line on pull requests from outside the
project.

The template asks for the root cause, why the fix is the proper one, and
whether any part is a workaround. A check (`.github/workflows/pr-body.yml`)
refuses a pull request whose description leaves those out. For a new feature
with nothing to fix, write "Not a fix" under Root cause.

A change comes with its check: a new feature adds one for what it does, and a
fix adds one that fails without it, or adds the case to a check that is
already there (docs/building.md lists them all). If something can only be
seen on a real handheld, say so in the pull request.

Run the checks that cover what you change (`make check-<name>`; the Makefile
lists them), and say in the pull request what you checked on a real handheld
and what you did not. A pull request is ready to merge once `make preflight`
passes on main with it merged (every check that usually takes under a
minute, on every core: a few minutes); one that adds a handheld, or a row of
one in a shared file, also runs `make check-handhelds`. The merge runs every
check (docs/building.md, "Merging several pull requests").

A new feature is planned for every handheld. Its pull request says which ones
it covers, and for each other one why not: the part it lacks, or what is left
to build or to try there. You do not need to own them all: "not tried yet" is
a fine answer, and someone who has that handheld can take it from there.
[What each handheld has](docs/feature-matrix.md) keeps the list: add the
feature's row in `tools/feature-matrix.py` and its lines in
`config/feature-gaps`, run `make feature-matrix`, then
`make check-feature-matrix`, which fails while a profile field, a build helper
or a plastron package has no row, or a cell that is no Yes has no reason.

## The license of what you contribute

ZyperOS is under the GPL, version 3, with the additional terms in
[NOTICE](NOTICE): the ZyperOS name, Zyper and the logos stay the project's,
and the credits in the About screen are kept. By opening a pull request you
agree that what you contribute is under the same license and the same terms.
Code you bring in from another project keeps its own license: say which in
the pull request, and add it to [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md).

## Adding a device

A new handheld follows [docs/porting.md](docs/porting.md): the steps in the
order a port is done, which handheld to copy for each part, the files and
checks of each step, what each feature needs, and what makes a port
mergeable. Post it on the
[ZyperOS Board](https://zyperos.com/board) first, with its chip, its boards
and its stock firmware, and say what already works on a real unit. Every hardware fact in a port says where it
comes from, and its device code stays in its own files.

The guide's table ["What a complete port
has"](docs/porting.md#what-a-complete-port-has) lists every part a new
handheld comes with, the 3D model, the page and the README line among them,
and `make check-port-complete` says which are missing. A draft with some
missing is welcome, and we help with them.
