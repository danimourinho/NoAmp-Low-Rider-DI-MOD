######################################
#
# noamp-lrdi  (MOD package file)
#
# Builds NoAmp Low Rider DI for MOD Duo, Duo X and Dwarf from this GitHub repo at a given commit.
# Upload this file at https://builder.mod.audio/buildroot with your MOD connected over USB, or put it
# in mod-plugin-builder at plugins/package/noamp-lrdi/noamp-lrdi.mk.
#
# NOAMP_LRDI_VERSION is the FULL 40-character commit hash to build
# (GitHub: Commits -> copy button, or `git rev-parse HEAD`).
# The filename must match the variable prefix: noamp-lrdi.mk -> NOAMP_LRDI_.
#
# Everything the MOD build needs (DPF, chowdsp_wdf) is vendored under mod/, so no git submodules are
# fetched: the desktop build's JUCE submodule is large and the MOD build doesn't use it.
#
######################################

NOAMP_LRDI_VERSION = 1b42647fdf4acb727c4ef8b3ae042179b0a7d11a
NOAMP_LRDI_SITE = https://github.com/danimourinho/NoAmp-Low-Rider-DI-MOD.git
NOAMP_LRDI_SITE_METHOD = git
NOAMP_LRDI_BUNDLES = noamp-lrdi.lv2

NOAMP_LRDI_TARGET_MAKE = $(TARGET_MAKE_ENV) $(TARGET_CONFIGURE_OPTS) $(MAKE) NOOPT=true -C $(@D)/mod

define NOAMP_LRDI_BUILD_CMDS
	$(NOAMP_LRDI_TARGET_MAKE)
endef

define NOAMP_LRDI_INSTALL_TARGET_CMDS
	$(NOAMP_LRDI_TARGET_MAKE) install DESTDIR=$(TARGET_DIR) PREFIX=/usr
endef

$(eval $(generic-package))
