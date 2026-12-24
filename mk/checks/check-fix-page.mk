CHECKS += check-fix-page
#| zyperos.com/fix/, where a card that did not start leads (the TrimUI missing-files screen's QR code,
#| ZyperOS Installer's last page): built in each of ZyperOS's languages with every text translated,
#| what to do when the Installer can't update the card (Erase and install, which erases it), in the sitemap, and linked from the TrimUI handhelds' and the R36S's pages

check-fix-page:
	@python3 tools/fix-page-check.py
