################################################################################
#
# criu: a running process to files and back, for a Java phone game's save
# states (diatom/src/procstate.h)
#
################################################################################

CRIU_VERSION = 4.3.1
CRIU_SITE = $(call github,checkpoint-restore,criu,v$(CRIU_VERSION))
# The program is GPL-2.0; lib/, which is not built, is LGPL-2.1
CRIU_LICENSE = GPL-2.0
CRIU_LICENSE_FILES = COPYING
CRIU_DEPENDENCIES = host-pkgconf host-protobuf-c libnet libnl protobuf-c util-linux

# CRIU's makefile adds its own to CFLAGS and HOSTCFLAGS, which a value on
# make's command line would replace: the target's go in USERCFLAGS, the
# host's in the environment. protobuf is the host's: its descriptor.proto,
# for the protoc that reads it. The optional parts are off, so nothing that
# happens to be in staging changes what is built: GnuTLS is for images sent
# over a network, LZ4 for packed ones, which Diatom packs itself.
CRIU_MAKE_ENV = \
	$(TARGET_MAKE_ENV) \
	HOSTCFLAGS="$(HOST_CFLAGS)"
CRIU_MAKE_OPTS = \
	ARCH=aarch64 \
	SUBARCH=aarch64 \
	CROSS_COMPILE="$(TARGET_CROSS)" \
	HOSTCC="$(HOSTCC)" \
	CC="$(TARGET_CC)" \
	LD="$(TARGET_LD)" \
	USERCFLAGS="$(TARGET_CFLAGS)" \
	PKG_CONFIG="$(PKG_CONFIG_HOST_BINARY)" \
	GOOGLE_INCLUDE="$(HOST_DIR)/include/google/protobuf" \
	NO_GNUTLS=1 \
	NO_LZ4=1 \
	WERROR=0

define CRIU_BUILD_CMDS
	$(CRIU_MAKE_ENV) $(MAKE) -C $(@D) $(CRIU_MAKE_OPTS) criu
endef

define CRIU_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/criu/criu $(TARGET_DIR)/usr/sbin/criu
endef

$(eval $(generic-package))
