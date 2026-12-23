# Packages in plastron's Anbernic RG35XX SP image

Made from Buildroot's manifest of a release build by
`scripts/third-party.py`. A release's sources tar carries each one's
license text and source; `THIRD-PARTY.md` says more about the kernel,
the boot loader and the closed parts.

| Package | Version | License | From |
|---|---|---|---|
| alsa-lib | 1.2.15.3 | LGPL-2.1+ (library), GPL-2.0+ (aserver) | https://www.alsa-project.org/files/pub/lib |
| busybox | 1.37.0 | GPL-2.0, bzip2-1.0.4 | https://www.busybox.net/downloads |
| dav1d | 1.5.3 | BSD-2-Clause | https://download.videolan.org/pub/videolan/dav1d/1.5.3 |
| diatom | from its repository | MPL-2.0 | Diatom, https://github.com/tarikbc/ZyperOS (diatom/) |
| dropbear | 2026.91 | MIT, BSD-2-Clause, Public domain, Unlicense, WTFPL | https://matt.ucc.asn.au/dropbear/releases |
| exfatprogs | 1.2.9 | GPL-2.0+ | https://github.com/exfatprogs/exfatprogs/releases/download/1.2.9 |
| expat | 2.8.1 | MIT | https://github.com/libexpat/libexpat/releases/download/R_2_8_1 |
| ffmpeg | 6.1.5 | LGPL-2.1+, libjpeg license | https://ffmpeg.org/releases |
| freetype | 2.14.3 | FTL or GPL-2.0+ | https://download.savannah.gnu.org/releases/freetype |
| gcc-final | 15.2.0 | GPL-3.0-with-GCC-exception | https://ftpmirror.gnu.org/gcc/gcc-15.2.0 |
| glibc | 2.42-67-g4ebd33dd77eabe8d4c45232bed4b42a31d2f9edc | GPL-2.0+ (programs), LGPL-2.1+, BSD-3-Clause, MIT (library) | https://sourceware.org/git/glibc.git |
| hostapd | 2.11 | BSD-3-Clause | http://w1.fi/releases |
| hwdog | 1.0 | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| jimtcl | 0.83 | BSD-2-Clause | https://github.com/msteveb/jimtcl/archive/0.83 |
| jpeg-turbo | 3.1.2 | IJG (libjpeg), BSD-3-Clause (TurboJPEG), Zlib (SIMD) | https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/3.1.2 |
| libcurl | 8.20.0 | curl | https://curl.se/download |
| libdrm | 2.4.131 | MIT | https://dri.freedesktop.org/libdrm |
| libglvnd | 1.7.0 | libglvnd license, Apache-2.0 (Khronos headers), MIT (Xorg; mesa; cJSON), BSD-1=Clause (uthash) | https://gitlab.freedesktop.org/glvnd/libglvnd/uploads/c24806c283070dc70700234ca8ffacf8 |
| libnl | 3.11.0 | LGPL-2.1+ | https://github.com/thom311/libnl/releases/download/libnl3_11_0 |
| libopenssl | 3.6.2 | Apache-2.0 | https://github.com/openssl/openssl/releases/download/openssl-3.6.2 |
| libpng | 1.6.58 | Libpng-2.0 | https://downloads.sourceforge.net/project/libpng/libpng16/1.6.58 |
| libpthread-stubs | 0.5 | MIT | http://xcb.freedesktop.org/dist |
| libusb | 1.0.30 | LGPL-2.1+ | https://github.com/libusb/libusb/releases/download/v1.0.30 |
| libxcrypt | 4.5.2 | LGPL-2.1+ | https://github.com/besser82/libxcrypt/releases/download/v4.5.2 |
| libzlib | 1.3.2 | Zlib | https://www.zlib.net |
| linux | 7.2 | GPL-2.0 | https://cdn.kernel.org/pub/linux/kernel/v7.x |
| linux-firmware | 20251011 | Proprietary | https://cdn.kernel.org/pub/linux/kernel/firmware |
| linux-headers | 6.19.14 | GPL-2.0 | https://cdn.kernel.org/pub/linux/kernel/v6.x |
| mesa3d-px2 | 26.2.6 | MIT, SGI, Khronos | https://archive.mesa3d.org |
| powerkey | 1.0 | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| rg35xxsp-rootswitch | from its repository | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| sdl2 | 2.32.10 | Zlib | http://www.libsdl.org/release |
| sdl2_image | 2.8.12 | Zlib | http://www.libsdl.org/projects/SDL_image/release |
| sdl2_ttf | 2.24.0 | Zlib | http://www.libsdl.org/projects/SDL_ttf/release |
| splash | 1.0 | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| sqlite | 3.51.3 | blessing | https://www.sqlite.org/2026 |
| syncthing | 2.2.0 | MPL-2.0, vendored dependencies licenses probably not listed | https://github.com/syncthing/syncthing/releases/download/v2.2.0 |
| tzdata | 2026b | Public domain | https://www.iana.org/time-zones/repository/releases |
| usb_modeswitch | 2.6.2 | GPL-2.0+, BSD-2-Clause | http://www.draisberghof.de/usb_modeswitch |
| usb_modeswitch_data | 20251207 | GPL-2.0+ | http://www.draisberghof.de/usb_modeswitch |
| usbdrive | 1.0 | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| usbrole | 1.0 | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| util-linux | 2.41.4 | GPL-2.0+, BSD-4-Clause, LGPL-2.1+ (libblkid, libfdisk, libmount), BSD-3-Clause (libuuid), BSD-2-Clause (xxhash), ISC (rfkill), MIT (hardlink, flock) | https://cdn.kernel.org/pub/linux/utils/util-linux/v2.41 |
| wireless-regdb | 2026.05.30 | ISC | https://cdn.kernel.org/pub/software/network/wireless-regdb |
| wpa_supplicant | 2.11 | BSD-3-Clause | http://w1.fi/releases |
| x264 | baee400fa9ced6f5481a728138fed6e867b0ff7f | GPL-2.0+ | https://code.videolan.org/videolan/x264.git |
| xz | 5.8.3 | Public Domain, BSD-0-Clause, GPL-2.0+, GPL-3.0+, LGPL-2.1+ | https://github.com/tukaani-project/xz/releases/download/v5.8.3 |
| zyperos | from its repository | GPL-3.0+ | ZyperOS, https://github.com/tarikbc/ZyperOS |
| zyperos-eq | 1.0 | GPL-3.0 (plugin), LGPL-2.1+ (ladspa.h) | plastron, https://github.com/ericreinsmidt/plastron |
