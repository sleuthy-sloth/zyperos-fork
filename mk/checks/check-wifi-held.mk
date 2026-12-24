CHECKS += check-wifi-held
#| a USB adapter's Wi-Fi at a start (launch.sh's `wifi_adapter_on`, lifted out of the script, and each
#| `wifi_follow` that calls it): on when it was left on; left off once at the start after one that was
#| reset as the adapter came up (crashlog's summary, `wifi=usb`), the setting as it was and the log
#| saying why; on again when the adapter is pulled and put back

check-wifi-held:
	@sh tools/wifi-held-check.sh
