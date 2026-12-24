################################################################################
#
# 7zip: 7-Zip's own program for Linux, for the port stores' .7z packages
#
################################################################################

7ZIP_VERSION = 26.06
7ZIP_SOURCE = 7z$(subst .,,$(7ZIP_VERSION))-src.tar.xz
7ZIP_SITE = https://github.com/ip7z/7zip/releases/download/$(7ZIP_VERSION)
# The archive has no folder of its own: Asm, C, CPP and DOC at its top
7ZIP_STRIP_COMPONENTS = 0
7ZIP_LICENSE = LGPL-2.1+, BSD-3-Clause (LZFSE, Zstandard), BSD-2-Clause (XXH64)
7ZIP_LICENSE_FILES = DOC/License.txt DOC/copying.txt
7ZIP_CPE_ID_VENDOR = 7-zip
7ZIP_CPE_ID_PRODUCT = 7-zip

# DISABLE_RAR: neither RAR's formats nor its decoders are built, so no file
# under the unRAR restriction is in the program. The empty CFLAGS_WARN_WALL
# takes the makefile's -Werror out, which a newer compiler's new warning
# would stop. Its own arm64 assembler for LZMA and the checksums is used
# where the target is one.
7ZIP_MAKE_OPTS = \
	CROSS_COMPILE="$(TARGET_CROSS)" \
	CC="$(TARGET_CC)" \
	CXX="$(TARGET_CXX)" \
	CFLAGS_BASE2="$(TARGET_CFLAGS)" \
	CXXFLAGS_BASE2="$(TARGET_CXXFLAGS)" \
	LDFLAGS_STATIC_3="$(TARGET_LDFLAGS)" \
	CFLAGS_WARN_WALL= \
	DISABLE_RAR=1 \
	O=b/target

ifeq ($(BR2_aarch64),y)
7ZIP_MAKE_OPTS += IS_ARM64=1 USE_ASM=1
endif

define 7ZIP_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D)/CPP/7zip/Bundles/Alone2 \
		-f makefile.gcc $(7ZIP_MAKE_OPTS)
endef

# The names p7zip gave its programs, which scripts look for
define 7ZIP_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/CPP/7zip/Bundles/Alone2/b/target/7zz \
		$(TARGET_DIR)/usr/bin/7zz
	$(foreach n,7z 7za 7zr,ln -sf 7zz $(TARGET_DIR)/usr/bin/$(n)$(sep))
endef

$(eval $(generic-package))
