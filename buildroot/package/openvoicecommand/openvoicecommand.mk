################################################################################
#
#  OpenVoiceCommand: spoken commands for the X6100 GUI
#
################################################################################

# Until OpenVoiceCommand has its own repository, the sources come from the
# openvoicecommand/ directory of the GUI tree, set in local.mk:
#   OPENVOICECOMMAND_OVERRIDE_SRCDIR = /path/to/x6100_gui/openvoicecommand
OPENVOICECOMMAND_VERSION = 0.1
OPENVOICECOMMAND_SITE = $(BR2_EXTERNAL_X6100_PATH)/../x6100_gui/openvoicecommand
OPENVOICECOMMAND_SITE_METHOD = local
OPENVOICECOMMAND_LICENSE = GPL-3.0+ (ovcd), Apache-2.0 (Vosk and its model), \
	LGPL-2.1+ (glibc), GPL-3.0 with GCC Runtime Library Exception (GCC runtime)
OPENVOICECOMMAND_LICENSE_FILES = COPYING runtime/licenses/Apache-2.0 \
	runtime/licenses/glibc.copyright runtime/licenses/gcc-runtime.copyright

# ovcd and the libraries are prebuilt for glibc (tools/build.sh): the
# image's own C library is not glibc, so nothing is compiled here.
OPENVOICECOMMAND_DIR_DST = $(TARGET_DIR)/usr/share/openvoicecommand

define OPENVOICECOMMAND_INSTALL_TARGET_CMDS
	rm -rf $(OPENVOICECOMMAND_DIR_DST)
	mkdir -p $(OPENVOICECOMMAND_DIR_DST)/bin $(OPENVOICECOMMAND_DIR_DST)/lib
	$(INSTALL) -m 0755 $(@D)/runtime/bin/ovcd $(OPENVOICECOMMAND_DIR_DST)/bin/
	$(INSTALL) -m 0755 $(@D)/runtime/lib/ld-linux-armhf.so.3 $(OPENVOICECOMMAND_DIR_DST)/lib/
	$(INSTALL) -m 0644 $(@D)/runtime/lib/libc.so.6 $(@D)/runtime/lib/libm.so.6 \
		$(@D)/runtime/lib/libdl.so.2 $(@D)/runtime/lib/libpthread.so.0 \
		$(@D)/runtime/lib/libstdc++.so.6 $(@D)/runtime/lib/libgcc_s.so.1 \
		$(@D)/runtime/lib/libatomic.so.1 $(@D)/runtime/lib/libvosk.so \
		$(OPENVOICECOMMAND_DIR_DST)/lib/
	cp -r $(@D)/runtime/model $(@D)/runtime/licenses $(OPENVOICECOMMAND_DIR_DST)/
	$(INSTALL) -m 0644 $(@D)/COPYING $(@D)/README.md $(OPENVOICECOMMAND_DIR_DST)/
	$(INSTALL) -m 0644 $(@D)/runtime/README.md $(OPENVOICECOMMAND_DIR_DST)/README_runtime.md
endef

$(eval $(generic-package))
