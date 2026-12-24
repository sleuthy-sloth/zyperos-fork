CHECKS += check-ssh-game
#| SSH over USB on a start that goes straight back into a game (src/usblink.h's usblink_first_look):
#| the real launcher as the R36S, with desk mode's stand-in cable, usbrole, computer and Diatom. The
#| link is bound with the game up, a computer that takes it gets its SSH, and nothing is asked over the
#| game, but on the home once it ends; the same on a start to the home; nothing bound and the port a
#| host with SSH over USB or Developer Mode off; and the Pixel 2, whose start asks for the link itself

# On an R36S back in its game, SSH over USB had kept the port for the
# computer and bound no link, so the computer saw nothing and SSH waited
# until the game was left
check-ssh-game: native
	@python3 tools/ssh-game-check.py
