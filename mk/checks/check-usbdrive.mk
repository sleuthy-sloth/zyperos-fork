CHECKS += check-usbdrive
#| plastron's usbdrive (src/drive.c), the card as a USB drive: never exported while mounted,
#| held, or taken by a file system the kernel still has on it; an export ends on the computer's eject, the cable out for 1.5 s, POWER, or no computer in
#| a minute; the page's numbers (src/drivestat.c): the totals and speeds as the page shows them,
#| each way idle at 0 two seconds after its last sector, a pause that keeps the speed, both ways at
#| once, never redrawn while idle, a counter that goes back, the clock's wrap; and the atlas
#| (src/atlas.c), read as untrusted: a broken one refused (a missing glyph, a glyph taller than its
#| slots, rects that overflow or are inverted, a huge picture), a row from the left or
#| right-aligned, cut at its slot, the slot cleared first, and a layout that skipped the parser
#| still drawing only inside its slot; the page on a framebuffer (src/panel_fb.c, on two stand-in
#| fb0s): a slot written again, the brightness bar and B's question each on the panel as they are
#| written, never panned for where the display scans the page (the Brick's), panned once each where
#| the panel shows a copy made at each pan (the Smart Pro's fb0, turned by the G2D, its rotate
#| 0x300); a picture's way onto a DRM panel (src/panel.h): turned on a portrait one of its size,
#| as the handheld's facts say on a square one, not at all on another size; bright.txt read as untrusted
#| (rungs 1 to 255 going up, the level on them, the bar inside the picture, a 1280x720 panel's too,
#| and its ladder alone where no live page came up); A, B and MENU the
#| codes the launcher's own table has for the handheld (tools/usbdrive-keys-check.sh); the handheld's buttons (src/drive.c drv_key):
#| FUNCTION and volume step the rungs and stop at the ends, each rung said to the side lights as
#| `level brightness RUNG TOP`, volume alone does nothing, B ejects at once unless the computer may
#| still be copying (then it asks: A ejects, B keeps): a write in the last 5 s, more than 1 MB
#| dirty, or the gadget's counters unreadable, which always asks; /proc/<pid>/io and
#| /proc/meminfo's Dirty read as the kernel writes them, and where the computer running it has
#| one, its kernel's own /proc/self/io read and a 4 KB write seen in its wchar; across the
#| clock's wrap; the side lights'
#| line (src/drivestat.c dst_lights_line): each way's bytes a second over the last look alone, a
#| way under 64 KB/s still, `move 0 0` once when both go still, a short look counted at its length,
#| a counter that goes back; and the drive the gadget's one configuration while the card is the
#| computer's (src/cfgaside.c on a gadget made in a folder, configfs's mkdir and rmdir faked): the
#| Pixel 2's c.2 "Fed by a handheld" set aside and made again after with its string, MaxPower and
#| link, the Brick's c.1 alone untouched, and one that will not go leaving every configuration as it
#| was and no drive; on a port with no power to read (the R36S's), the cable's end the gadget's bus
#| suspended once the computer had it awake, at once, an earlier suspend never; and usbdrive's hold
#| for usbrole (src/hostport.c) written whole, its owner's alone, never through a link, and let go,
#| and the gadget's "suspended" read under the controller's device whatever its number; and what the
#| drive tells a computer it is (src/inquiry.h), split as the kernel answers INQUIRY with it: vendor
#| ZyperOS, which ZyperOS Installer knows a Flash Drive by and never writes a card image onto, and
#| the product, the games partition, whole, nothing cut into the revision; the second card's drive
#| (lun.1) the same vendor with its own product, "Second card"; a partition's /sys stat read, two
#| drives' added up; and the second card as a second drive: the function's LUNs on a stand-in
#| folder with configfs's rules faked (src/luns.c): lun.1 made before the function goes in c.1
#| and removed after it left, then the function, its attributes (removable, read-write, FUA, the
#| inquiry) then its file, a second card the kernel will not open leaving the system card alone,
#| a games partition refused leaving nothing; the drive's USB serial while it is a drive (Windows
#| showed no disk for a second LUN without one): the NCM address's 12 hex digits in capitals, empty
#| again after, a gadget's own serial left alone, none made from an address not as the kernel
#| writes it or from none; the export's end only once both drives are ejected,
#| either first; B taking both drives' media; and the card borrowed from cardslot
#| (src/second.c): its state file as cardslot writes it, lent when mounted, ejected, unreadable or
#| failed (never while read or checked, held, or with no card), "hold" and "release" written to a
#| stand-in FIFO (never with nobody reading, never into a plain file), the hold followed on a
#| stand-in state file to a stand-in cardslot's answer: held, refused busy, the card pulled out;
#| its partition, or the whole card when none was chosen, never a path outside /dev, and never a
#| card still mounted; and the states usbdrive lends the card in the same as those the launcher
#| draws its page for two drives in (src/second.c's and src/usbdrive_screen.c's LEND lists, each
#| state one cardslot writes and the launcher reads)
