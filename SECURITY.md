# Security

ZyperOS runs on handhelds that join people's Wi-Fi, open File Transfer on
their network, talk to their phones and computers, and update themselves.
If you find a way to misuse any of that, please tell me privately first.

## How to report

Use GitHub's private report:
[Report a vulnerability](https://github.com/tarikbc/ZyperOS/security/advisories/new)
(also under the **Security** tab of this repository). Only I see it, and we
can talk it through there until a fix is out.

Please do not disclose it in public, on the ZyperOS Board, on Discord or in
a pull request, before a fix is released.

A good report says:

- the handheld and the ZyperOS version (MENU > About)
- what someone can do, and from where (the same Wi-Fi, a USB cable, a phone)
- the steps to show it, and the logs if you have them (File Transfer >
  Download logs)

## What is covered

The latest release on the Releases page, and `main`. Test cards and release
candidates are fixed by the next release, not on their own.

The closed graphics and Wi-Fi files that some handhelds need come from their
makers. I can report a problem in them upstream, but I cannot fix them here.

## After you report

I read every report, say whether I can reproduce it, and keep you posted on
the fix. When the release with the fix is out, I credit you in its notes,
unless you would rather not be named.
