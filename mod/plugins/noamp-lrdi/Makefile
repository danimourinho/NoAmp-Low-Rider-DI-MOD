#!/usr/bin/make -f
# DSP-only LV2 build. NAME = the bundle name; the binary is <NAME>_dsp.so.
NAME = noamp-lrdi
FILES_DSP = NoAmpPlugin.cpp
include ../../dpf/Makefile.plugins.mk
# The circuit model (../../../src/dsp) is shared with the desktop plugin; chowdsp_wdf is vendored,
# and mod/shim stands in for the one JUCE class the model uses (juce::dsp::Oversampling).
# chowdsp_wdf is a system include so its own warnings don't fail the gate.
BUILD_CXX_FLAGS += -std=gnu++17 -I../../../src -I../../shim -isystem ../../vendor/chowdsp_wdf/include
TARGETS = lv2_dsp
all: $(TARGETS)
