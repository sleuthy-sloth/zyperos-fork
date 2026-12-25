CHECKS += check-r36s-clones
#| the R36S clone boards: each overlay in board/r36s/overlays/clone-*.dtbo is dtc's build of its
#| .dts and holds its board's lines as the board's stock tree has them (the V12 clones' and the G80
#| boards', or the K36's, the R36 Ultra's and the R36Max's own: the panel's mode and init commands, its
#| reset, its power switch, enable line or RK817 rail, its PWM0 backlight where it has one, the sticks'
#| enable and which axes turn round, the speaker's amplifier
#| line and sound card, the second slot, the battery), written out by hand in the check, apart from
#| the script that makes them; the card carries the clone tree and every overlay, boot-prelude.cmd's
#| zy_clone= boots them, the installer's Clone boards are the same boards and the kernel has the
#| amplifier's driver; the clone tree and its overlays name no colours for their one red LED, but the
#| R36 Ultra's, which have a blue one too, on gpio0 PA0, and name both, and
#| the Y3506 tree deletes the genuine light with its colours (no LED Lights Color there). Each
#| board's sound, played from the files (the kernel's line boot-prelude.cmd
#| gives a clone, etc/default/jackswitch, jackswitch's rule, the clone tree's jack, the card its
#| overlay turns on): with nothing in the jack (its line low) the codec's Playback Mux is the
#| speaker's output (SPK, the class D, for the cards with the speaker on it; HP for the card with an
#| amplifier fed from the headphone output), with headphones in HP. The Y3506 boards (the R36S "Soy
#| Sauce") boot a tree of their own, rk3326-gameconsole-r36s-y3506-zyperos.dts, and their overlays
#| hold only the panel in its stock tree's native mode, the sound card (the class D alone, the class
#| D with its amplifier line on gpio3 PC4, or an amplifier on that line fed from HP) with the jack's
#| polarity, and the battery. Each card, run through the boot scripts, boots the tree its board goes
#| on with its overlay. Each overlay laid on the built tree it goes on is checked by the image build
#| (post-image.sh) and `make r36s-kernel`: the clone tree's jack active high there; on the Y3506
#| tree every button, the volume keys, the sticks, the RK817's interrupt, the DC port, the OTG
#| port's 5 V on the RK817's switch, both slots' UHS modes, the board's sound card and jack, the
#| light (one red LED, no two colours named) and the rails as the board's stock tree has them, and
#| no pin held twice. Host Python and
#| dtc, no device

# The R36S clone boards' overlays and their wiring (plastron/scripts/r36s-clone-check.py)
check-r36s-clones:
	@python3 -I plastron/scripts/r36s-clone-check.py
