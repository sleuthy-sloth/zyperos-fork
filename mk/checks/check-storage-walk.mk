CHECKS += check-storage-walk
#| MENU > System > Storage with a tab for each card, in the real launcher (DESIGN.md 11.32): desk
#| mode's dummy window as the R36S, cardslot a state file (`ZYPEROS_CARDSLOT_STATE`) and a FIFO
#| (`ZYPEROS_CARDSLOT_CTL`) of the walk's own, the card a folder (`ZYPEROS_CARD2`). MENU's row with
#| both cards' room; Storage on the System Card's tab, L1 nothing, R1 the Second Card's; Use for
#| Games off and on with its pop-ups; Eject asking cardslot "eject" and waiting under
#| "Ejecting..." for its answer, "ejected" and "refused eject busy"; Repair on a card whose check
#| found errors, asked first (Cancel asks nothing), "repair" on the FIFO and "Repairing..." until
#| the card is mounted again and read, then "refused repair busy", something left and nothing left
#| (no Repair row after); a card whose mount the kernel refused (its exFAT known): A Repair at its
#| foot, asked first, "Repairing..." until it is mounted and read, "It could not be repaired." when
#| it is refused again; an unreadable card no Repair; the card pulled out, "No card in TF2"; pulled out, and
#| put in again, after a repair and before the page has read it (`ZYPEROS_STORAGE_HOLD`, a file,
#| holds its walk): "Repairing..." ends and the tab says what is so; as the Pixel 2, one slot, and an
#| R36S whose system has no cardslot: no tab, MENU's row the system card's alone
