CHECKS += check-r36s-boards
#| the genuine R36S boards with a part of their own: each overlay in
#| board/r36s/overlays/board-*.dtbo is dtc's build of its .dts and holds what its board's own tree
#| has and nothing else (`board-r36xx`: the RK817's LDO9 as `vcc_wifi`, 3.3 V, always on, for the
#| R36XX's Wi-Fi chip, and its model, on the genuine tree's own LDO9 node, which stays empty for
#| every other board; `board-rgb20s`: the Powkiddy RGB20S's GPIO0_B7 to its rumble motor, `vcc_host`
#| off, the OTG controller on a fixed 5 V with no switch, PWM0 on and the joypad's rumble on it, and
#| its model; `board-motor`: the same parts for a genuine R36S whose owner added a motor on that
#| line, with no model, so the R36S's stays; `board-v30`: the R36S-V30's LDO9 the same way, with no
#| model, laid for a card whose `zy_board_id=` is `v30`; `board-r46h` and `board-r46hv22`: the
#| R46H's motor line
#| as the joypad's `rumble-gpios`, and the V22's battery capacity and curve); the light's colour
#| with its line low by board (`light-green`, `light-blue`: `led-low-color` on the genuine light
#| alone, over the tree's "green" or "blue"); the card carries every overlay, boot-slots.cmd lays
#| `zy_board=`'s after the panel's and `zy_light=`'s after the board's (cards run through the boot
#| scripts), a clone board never gets either, r36s-boot.txt names each commented out, and usbrole's
#| facts name each rail; each panel's overlay runs
#| the backlight at its stock tree's PWM period, and the 1024x768 panel
#| (the R46H's, the R45H's) alone asks for the DSI clock lane in LP-11 during its init sequence. Each overlay laid on the built genuine tree after each panel's is checked
#| by the image build (post-image.sh) and `make r36s-kernel`. Host Python and dtc, no device

# The genuine boards' own overlays and their wiring (plastron/scripts/r36s-board-check.py)
check-r36s-boards:
	@python3 -I plastron/scripts/r36s-board-check.py
