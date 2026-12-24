# Where to ask

Questions about building ZyperOS go to the Development channels of the [ZyperOS Discord](https://discord.gg/Ust8sE22Tm). A bug or an idea goes on the Board, and a question about one pull request goes on that pull request.

## Which place

| You have | It goes to |
|---|---|
| A question about the code, a build, desk mode or the Simulator | `#dev-general` on Discord |
| A question about one handheld's port, or about its test builds | That handheld's channel on Discord |
| A question about a Board item that you work on | A comment on the item |
| A question about a pull request | A comment on the pull request |
| Something that does not work in a release | [A bug on the Board](https://zyperos.com/board/new?kind=bug) |
| An idea, or a handheld that ZyperOS does not run on yet | [An idea on the Board](https://zyperos.com/board/new?kind=idea) |
| A security hole | Not in public. [SECURITY.md](../../SECURITY.md) says how to tell it privately. |

The Discord's bug and idea forums are closed. The Board took their place, so that a report is in one list, with its votes, its logs and the pull request that fixes it.

## The Development channels

| Channel | For |
|---|---|
| `#dev-general` | Building ZyperOS: the code, the Simulator, plastron and Diatom |
| `#dev-gkd-pixel` | The GKD Pixel 2 |
| `#dev-trimui-brick` | The TrimUI Brick and Brick Pro |
| `#dev-trimui-smart-pro` | The TrimUI Smart Pro and Smart Pro S |
| `#dev-r36-family` | The R36S and its variants |
| `#dev-rk3326-clones` | RK3326 clones and the BatleXP G350 |
| `#dev-anbernic-rgxx` | The Anbernic RG XX series |

Each handheld's channel is also where its test builds are announced.

When you join, the Discord asks what brings you to ZyperOS. Answer "I write code": you get the Developer role, and `#dev-general` is in your list. You can change your answers later in **Channels & Roles**, at the top of the channel list.

## What to put in a question

A question with these in it is easier to answer:

- **What you want to do,** in one line, before the detail.
- **The handheld,** and its board if that handheld has more than one.
- **The version.** On a handheld, the first page of About ZyperOS shows it. For a build of your own, give the commit: `git rev-parse --short HEAD`.
- **Your computer's system,** when the question is about a build.
- **The command as you typed it, and what it printed,** as text. A picture of a terminal cannot be searched or copied.
- **What you expected, and what came.**
- **What you tried already,** so nobody sends you there again.

Ask in the channel, not in a private message. The next person with the same question then finds the answer.

For a problem on a handheld, the logs say more than a description. [Sending the logs](../guide.md#sending-the-logs) says how to get them. Attach them to a bug on the Board, not to a Discord message: on the Board only the people who work on the bug can open them.
