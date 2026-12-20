#!/usr/bin/make -f
# MOD (LV2) build of NoAmp Low Rider DI. The desktop plugin is built with CMake from the repo root;
# this Makefile only builds the MOD bundle.
#
#   make                      build bin/noamp-lrdi.lv2 (DSP + TTL)
#   make install DESTDIR=...  install into $(DESTDIR)$(PREFIX)/lib/lv2
#   make clean
#
# Cross builds take CC/CXX/CXXFLAGS from the environment, which is what
# mod-plugin-builder and builder.mod.audio pass in.

PREFIX  ?= /usr/local
NAME    := noamp-lrdi
BUNDLE  := $(NAME).lv2

all: plugin bundle

plugin:
	$(MAKE) -C plugins/$(NAME)

bundle: plugin
	cp -r bundle/$(BUNDLE)/. bin/$(BUNDLE)/

install: all
	install -d $(DESTDIR)$(PREFIX)/lib/lv2/$(BUNDLE)
	cp -r bin/$(BUNDLE)/. $(DESTDIR)$(PREFIX)/lib/lv2/$(BUNDLE)/

clean:
	$(MAKE) -C plugins/$(NAME) clean
	rm -rf bin build

.PHONY: all plugin bundle install clean
