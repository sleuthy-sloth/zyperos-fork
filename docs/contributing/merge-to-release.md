# From merge to release

Your pull request is open and its checks pass. This page says what happens next: how it is merged, which build has it first, when players get it, and how its Board item moves at each step without anyone touching it.

## The path

| Step | What it is | The Board item says |
|---|---|---|
| The pull request is open | It names its item with `Fixes` or `Part of` | In progress, once you took the item |
| The merge | It goes into main, often with others, after every check | In progress, with the pull request shown as merged |
| A release candidate | A test build, `v1.1.3-rc.2`, for people on the Test channel | Ready to test |
| The release | `v1.1.3`, for everyone | Released |

A change to the website or to the Discord bot has no build to wait for. It is live at the merge, and its item goes to Released then.

## 1. Before the merge

A pull request is ready to merge once `make preflight` passes on main with it merged. Preflight is the quick part of the checks: every check that takes under a minute, and every check that reads what you changed. A pull request that adds a handheld, or a row for one in a shared file, also runs `make check-handhelds`.

Two things keep a ready pull request out of a merge:

- **It is a draft.** Mark it ready for review.
- **Its head moves.** The merge refuses a pull request that got a new push after its checks ran. Push what you have, then leave it.

## 2. The merge

Pull requests are merged in groups. `tools/merge-train.py` puts the group on main in a folder of its own and runs every check once for all of them: `make preflight` first, then `make check`, then the Linux checks in an Ubuntu 24.04 container.

- **When all pass,** each pull request is merged, in order.
- **When a check fails,** it runs again on main alone and on main with each pull request alone. The pull request whose tree fails it is left out, with the reason in its report, and the others go again.
- **When two pull requests change the same list** (the Makefile's list of checks, the table in `docs/building.md`), the lists are joined. Any other conflict stops the group at that pull request: merge main into your branch and solve it there.

So one failing pull request does not hold the others, and yours is not merged with a check that fails.

## 3. A release candidate

Before a release, test builds go out: release candidates, tagged `v<version>-rc.<n>`. Each is a pre-release on GitHub, built for every handheld.

A handheld gets it through System Update when its Update Channel is Test. The Stable channel never sees a pre-release.

When the first release candidate with your merge is out, your item goes to Ready to test, and everyone who follows it is asked to try it. [Test a build](test-a-build.md) is the tester's side of this.

- **Works for me** from a tester counts on the item.
- **Still broken** sends the item back to In progress and tells you. Your merged pull request then counts as a part of the fix, and the item waits for a new pull request that says `Fixes`.

## 4. The release

A release is tagged `v<version>`. Its notes are a file, `docs/releases/v<version>.md`, and they go to the Discord's releases channel.

Every handheld on the Stable channel is offered it by System Update. Your item goes to Released, with the version in it, and everyone who follows it hears so.

## How long it takes

There is no fixed day. The Board shows what is planned for each version: narrow its list with "Planned for". An item that is merged and waits for a build stays near the top of the list.

## What comes next

- [Find something to do](find-work.md): the `Fixes` and `Part of` lines, and what each status means.
- [The checks](../reference/checks.md): what `make preflight` and `make check` run.
- [docs/releases/README.md](../releases/README.md): how a release is built and published, for the person who makes one.
