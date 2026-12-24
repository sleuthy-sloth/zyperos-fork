CHECKS += check-plastron-flavors
#@ handhelds
#| plastron's flavors (`plastron/buildroot/board/<board>/<flavor>.flavor`, `plastron/scripts/flavor.sh`),
#| which plastron's build, release and package list and `tools/release.sh` read in place of a list of
#| devices: each one's defconfig and fragments are there; a handheld's flavor names the device its
#| system's `BR2_PLASTRON_DEVICE` says, with its name and SoC family; one flavor a handheld and one for
#| every `config/device/<id>.mk`; every device in `config/devices` has one with `RELEASE=1`, whose
#| board has its `release-sources.sh`; and a handheld's with `RELEASE=1` names in `IMAGE_NEEDS` the
#| dropbear and dropbearkey that USB File Transfer and Developer Mode run (`src/sshlink.c`), so
#| plastron's release fails on an image without them; and every system with Dropbear takes
#| `board/zyperos/dropbear-localoptions.h`, so no RSA key under 2048 bits logs in

check-plastron-flavors:
	@python3 tools/plastron_flavors.py
