CHECKS += check-gone-links
#| a network that is gone leaves no name server behind (plastron's
#| `/usr/share/udhcpc/default.script.d/gone-links`, on every handheld): a phone's USB tethering
#| unplugged, then Wi-Fi's lease, and only Wi-Fi's lines are left in `/etc/resolv.conf`, in their
#| order; both there, nothing goes; a line with no interface stays; written through the link into
#| `/run`; and the TrimUI ones' images get it as well

check-gone-links:
	@sh tools/gone-links-check.sh
