## Board item

<!-- The ZyperOS Board item this works on (https://zyperos.com/board), on its own line: "Fixes zyperos.com/board/123" when it does the whole item, "Part of zyperos.com/board/123" when it does a part. The item then shows this pull request and moves on its own when it merges and ships. No item yet? Post one first, so everyone can see what is being worked on. -->

Fixes zyperos.com/board/

## Root cause

<!-- What was wrong and why, with the evidence (a log line, a measurement, the code path). Say "proven" or "likely". For a new feature or a new device with nothing to fix: "Not a fix". -->

## Why this is the proper fix

<!-- How upstream Linux, the stock firmware or the other firmwares do it, and why this change matches. For a new device: where each hardware fact comes from. -->

## Workaround?

<!-- "No", or: what the workaround is, why the proper fix has to wait, what the proper fix is, and the maintainer's OK. See CONTRIBUTING.md. -->

## What changes

<!-- A new feature is planned for every handheld: say which ones this covers, and for each other one why not (the part it lacks, not built yet, or not tried yet). A new handheld names each row of docs/feature-matrix.md it leaves open. Both run make feature-matrix, then make check-feature-matrix. -->

## Checked

<!-- The make check-* targets you ran, and what you tried on a real handheld. For a new device (docs/porting.md): the test card, who ran it on which board, and what worked. -->

## A new handheld

<!-- A handheld, or a board of one, that isn't here yet? Keep this list and tick what is in; delete the section for anything else. docs/porting.md, "What a complete port has", says what each part is, and `python3 tools/port-complete.py` says what is missing. A draft with parts missing is welcome: say which, and we'll help, with the 3D model and the page most of all. -->

- [ ] Its profile, the launcher's drawing, and its build if it has an image of its own
- [ ] Its 3D model, with the poster, thumbnail and music picture
- [ ] Its page on zyperos.com, the picture for links in each language, and its place in `site/devices.json`
- [ ] Its name in the README, the user guide, a blog post and `site/llms.txt`
- [ ] Its notes in `docs/devices/`
- [ ] ZyperOS Installer and the Android app, and its boards in `config/family-boards`
- [ ] `make check-port-complete` passes

## Not checked
