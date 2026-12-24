CHECKS += check-download-images
#| zyperos.com/download's card images grouped by how each is written, from ZyperOS Installer's own
#| table (`android/app/src/main/assets/installer-data.json`, `mk/site_devices.py`): the images that need
#| the Installer in its group, those with closed files wearing "Needs ZyperOS Installer" and asked
#| about before they download, the GKD Pixel 2's alone for any writer; in the page as written and as built

check-download-images:
	@python3 tools/download-images-check.py
