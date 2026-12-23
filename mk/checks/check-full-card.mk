CHECKS += check-full-card
#| a card with no room for the image's newer ZyperOS (plastron's `zyperos.init`, with the real
#| `update/apply.sh`), on a scratch card of a set size: full or nearly, the card's own ZyperOS is
#| untouched and starts, at that start and the next, and the launcher is told which version waits
#| and how much room it needs; once there is room the image's goes in, as a second folder kept for
#| Roll Back or over the card's file by file; a copy that fails half way leaves launch.sh and no file
#| cut short, and the next start finishes it; the launcher or systems.cfg missing put back, the
#| version before making way when nothing else does; and a new card's first copy as before
