################################################################################
#
# libxml2-compat: libxml2.so.2, for the ports built against a Debian or
# Ubuntu that has it
#
################################################################################

# The last series whose soname is libxml2.so.2, with the symbol versions
# (LIBXML2_2.4.30 and on) those ports are linked against; 2.14 dropped both.
# Not a second copy of Buildroot's libxml2: no image here has that one
LIBXML2_COMPAT_VERSION_MAJOR = 2.13
LIBXML2_COMPAT_VERSION = $(LIBXML2_COMPAT_VERSION_MAJOR).9
LIBXML2_COMPAT_SOURCE = libxml2-$(LIBXML2_COMPAT_VERSION).tar.xz
LIBXML2_COMPAT_SITE = \
	https://download.gnome.org/sources/libxml2/$(LIBXML2_COMPAT_VERSION_MAJOR)
LIBXML2_COMPAT_DL_SUBDIR = libxml2
LIBXML2_COMPAT_LICENSE = MIT
LIBXML2_COMPAT_LICENSE_FILES = Copyright
LIBXML2_COMPAT_CPE_ID_VENDOR = xmlsoft
LIBXML2_COMPAT_CPE_ID_PRODUCT = libxml2
LIBXML2_COMPAT_DEPENDENCIES = host-pkgconf

# HTTP as Debian has it: Armagetron Advanced reads its server list with
# xmlNanoHTTPOpen, which 2.13 leaves out by default. Nothing from staging,
# so what is built does not change with the packages beside it
LIBXML2_COMPAT_CONF_OPTS = \
	--with-http \
	--with-threads \
	--without-icu \
	--without-lzma \
	--without-python \
	--without-readline \
	--without-zlib

# Installed into a folder of its own, then the library alone into the image,
# under the name the loader asks for (Config.in)
define LIBXML2_COMPAT_INSTALL_TARGET_CMDS
	rm -rf $(@D)/compat-install
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) DESTDIR=$(@D)/compat-install install
	$(INSTALL) -D -m 0755 $(@D)/compat-install/usr/lib/libxml2.so.2 \
		$(TARGET_DIR)/usr/lib/libxml2.so.2
endef

$(eval $(autotools-package))
