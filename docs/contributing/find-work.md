# Find something to do

Every change to ZyperOS starts as an item on the [ZyperOS Board](https://zyperos.com/board). This page says how to pick one, how to tell everyone that you work on it, and how your pull request moves it to a release.

## 1. Sign in with GitHub

Anyone reads the Board. To work on an item, sign in there with your GitHub account. The Board then shows you a developer's buttons on each item.

A sign-in with Discord, Google or Apple lets you post, vote, comment and follow. It does not let you take an item.

## 2. Pick an item

[The Board's first list](https://zyperos.com/board) holds everything that is open, bugs and ideas together. What is in progress comes first, then the items with the most votes. Narrow the list by words, by handheld, by kind or by the version an item is planned for.

Each item says where it stands:

| It says | It means |
|---|---|
| New | Someone posted it, and a maintainer has not accepted it yet. Nobody can take it. |
| Accepted | It is on the Board, and it waits for someone to work on it. |
| In progress | Someone works on it. The item shows who, and their pull requests. |
| Ready to test | Its fix is merged, and a test build has it. |
| Released | A release has it. |

An Accepted item with the mark **Needs design** is not ready for code yet: how it looks or works is not agreed.

Not ready to start, but you want an item? Press **I'm interested**. Others see your name on it, and the Board keeps a list of what you marked. It does not take the item.

Nothing on the Board for what you want to do? [Post it first](https://zyperos.com/board/new). A maintainer accepts it, and then you take it. A new handheld is an item too: [Contributing to ZyperOS](../../CONTRIBUTING.md#adding-a-device) says what to put in it.

## 3. Say that you work on it

On an Accepted item, press **Work on it**. The item goes to In progress with your name, and everyone who follows it hears so.

- **On an item that needs design,** the button says **Ask to work on it**. The item waits for a maintainer's OK, which comes once the design is agreed. An ask that gets no answer in 14 days ends.
- **On an item that someone works on,** the button says **Join** with their name. It adds you to the work.
- **You can work on 5 items at a time.** Finish one or let one go to take a sixth.

Your name stays on an item while something happens on it: a pull request that names it, a comment of yours, or a press on **Still on it**. After 14 days with none of these, the item opens for others again. The Board tells you 3 days before.

Press **Let it go** when you stop. Nobody minds, and the item is free for the next person at once.

## 4. Link your pull request

A developer who is signed in sees a line to copy on each open item. Put it in your pull request's description, on a line of its own:

| The line | When |
|---|---|
| `Fixes zyperos.com/board/123` | The pull request does the whole item. |
| `Part of zyperos.com/board/123` | The pull request does a part of it. |

One item is one pull request where that is possible: it is easier to review and to test. Work that must go in parts says `Part of` in each part and `Fixes` in the last one. The item moves only when a pull request that says `Fixes` is merged and no other pull request linked to it is still open.

From there the item moves by itself:

1. The item shows your pull request, with its state: draft, open, merged or closed.
2. When the first test build with your merge is out, the item goes to Ready to test. Everyone who follows it is asked to try it.
3. When a release has it, the item goes to Released.

A change to the website or to the Discord bot has no build to wait for. Its item goes to Released at the merge.

A pull request from outside the project that has no such line gets one comment that points to the Board, and its check named "Board item" waits for the line. [Contributing to ZyperOS](../../CONTRIBUTING.md) says what else the description needs.

## 5. Read a bug's logs

A bug often comes with the logs of the handheld that showed it. Logs hold a person's own details, so the Board opens them only for the people who work on that item. Take the item first.

The Board also asks that your GitHub account is 30 days old. With a newer account, a maintainer can let you in: say so in a comment on the item.

## The Board from a coding tool

The Board is also an MCP server. A coding tool that speaks MCP can search the items, read one with its comments and pictures, and take it as you. [For developers](https://zyperos.com/board/developers) on the Board says how to connect.

## What comes next

- [Contributing to ZyperOS](../../CONTRIBUTING.md): the rule of the root cause, and what a pull request needs.
- [The checks](../reference/checks.md): which checks read what you changed.
- [From merge to release](merge-to-release.md): what happens after your pull request is ready.
- [Where to ask](ask.md): when you are stuck.
