################################################################################
#
# zyperos-criu: CRIU, a running process to files and back, for a Java phone
# game's save states (diatom/src/procstate.h)
#
################################################################################

ZYPEROS_CRIU_VERSION = 4.3.1
# Its own name: Buildroot had a criu until 2026 and keeps BR2_PACKAGE_CRIU as
# a removed one, which stops a build that sets it
ZYPEROS_CRIU_SOURCE = criu-$(ZYPEROS_CRIU_VERSION).tar.gz
ZYPEROS_CRIU_SITE = $(call github,checkpoint-restore,criu,v$(ZYPEROS_CRIU_VERSION))
# The program is GPL-2.0; lib/, which is not built, is LGPL-2.1
ZYPEROS_CRIU_LICENSE = GPL-2.0
ZYPEROS_CRIU_LICENSE_FILES = COPYING
# libcap for its header alone, sys/capability.h: the program does not link it
ZYPEROS_CRIU_DEPENDENCIES = host-pkgconf host-protobuf-c libcap libnet libnl protobuf-c util-linux

# CRIU's makefile adds its own to CFLAGS and HOSTCFLAGS, which a value on
# make's command line would replace: the target's go in USERCFLAGS, the
# host's in the environment. protobuf is the host's: its descriptor.proto,
# for the protoc that reads it. The optional parts are off, so nothing that
# happens to be in staging changes what is built: GnuTLS is for images sent
# over a network, LZ4 for packed ones, which Diatom packs itself.
ZYPEROS_CRIU_MAKE_ENV = \
	$(TARGET_MAKE_ENV) \
	HOSTCFLAGS="$(HOST_CFLAGS)"
ZYPEROS_CRIU_MAKE_OPTS = \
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

define ZYPEROS_CRIU_BUILD_CMDS
	$(ZYPEROS_CRIU_MAKE_ENV) $(MAKE) -C $(@D) $(ZYPEROS_CRIU_MAKE_OPTS) criu
endef

define ZYPEROS_CRIU_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/criu/criu $(TARGET_DIR)/usr/sbin/criu
endef

$(eval $(generic-package))
