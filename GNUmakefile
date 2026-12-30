# Standalone POSIX build; parent RustyRig build uses rules.mk.
# SPDX-License-Identifier: GPL-2.0-only
.DEFAULT_GOAL := all
CC ?= cc
CFLAGS += -std=gnu2x
PKG_CONFIG ?= pkg-config
# Diagnose a missing executable before probing installed development libraries.
# Pure maintenance targets must remain usable without the build toolchain.
ifneq ($(strip $(if $(MAKECMDGOALS),$(filter-out clean distclean uninstall gmatrix-clean src-deb source-deb,$(MAKECMDGOALS)),all)),)
ifeq ($(shell $(PKG_CONFIG) --version >/dev/null 2>&1 && echo yes),)
$(error Required build tool '$(PKG_CONFIG)' is missing or not executable. Install pkg-config (Debian/Devuan: apt install pkg-config; Fedora: dnf install pkgconf-pkg-config; Arch: pacman -S pkgconf))
endif
endif
# Derive native distro layouts from the selected toolchain's pkg-config.
# Explicit PREFIX/LIBDIR remain authoritative (including cross builds).
BUILD_PC_PREFIX := $(shell $(PKG_CONFIG) --variable=prefix glib-2.0 2>/dev/null)
PREFIX ?= $(if $(BUILD_PC_PREFIX),$(BUILD_PC_PREFIX),/usr)
LIBDIR ?= $(if $(filter $(BUILD_PC_PREFIX),$(PREFIX)),$(shell $(PKG_CONFIG) --variable=libdir glib-2.0 2>/dev/null),$(PREFIX)/lib)
INCLUDEDIR ?= $(PREFIX)/include
BUILD_DIR ?= build
DESTDIR ?=
VERSION ?= $(strip $(shell cat .version))
SOVERSION ?= 1
DARWIN_HOST := $(filter Darwin,$(shell uname -s))
WITH_RTP ?= $(shell $(PKG_CONFIG) --exists libsrtp2 && echo true || echo false)

include sources.mk
OBJECTS := $(addprefix $(BUILD_DIR)/objects/,$(librrprotocol_objs))
# Reject source-list regressions: code in this library may be shared between
# client and server, but may not own either application's handlers.
.PHONY: check-boundary
check-boundary:
	@bad='$(filter srv.%.o cli.%.o http.api.o http.bans.o ws.auth.o ws.mediachan.o ws.serial.o cfg.servers.o,$(librrprotocol_objs))'; \
	 test -z "$$bad" || { printf 'Application-only objects in librrprotocol: %s\n' "$$bad" >&2; exit 1; }
	@for src in $(addsuffix .c,$(basename $(librrprotocol_objs))); do \
	  if grep -Eq '#[[:space:]]*include[[:space:]]*[<"](rrserver|rrclient|fwdsp)/' "$$src"; then \
	    echo "Forbidden application include in shared protocol: $$src" >&2; exit 1; \
	  fi; \
	done

PUBLIC_HEADERS := $(filter-out %.internal.h internal.h,$(notdir $(wildcard *.h)))
PACKAGES := librustyaxe glib-2.0 gio-2.0 openssl
ifeq ($(filter clean distclean uninstall src-deb source-deb,$(MAKECMDGOALS)),)
MISSING_PC_PACKAGES := $(strip $(foreach pkg,$(PACKAGES),$(if $(shell $(PKG_CONFIG) --exists $(pkg) 2>/dev/null && echo yes),,$(pkg))))
ifneq ($(MISSING_PC_PACKAGES),)
$(error Missing pkg-config development dependencies: $(MISSING_PC_PACKAGES). Install the corresponding development packages or check PKG_CONFIG_PATH)
endif
endif
RR_HOST_DEFINE := -DHOST_POSIX=1
ifeq ($(MSYSTEM),UCRT64)
RR_HOST_DEFINE := -DHOST_WINDOWS=1
endif
RR_CFLAGS := $(shell $(PKG_CONFIG) --cflags $(PACKAGES)) -I$(BUILD_DIR)/include -I$(BUILD_DIR)/generated $(RR_HOST_DEFINE)
RR_LIBS := $(shell $(PKG_CONFIG) --libs $(PACKAGES)) -largon2 -lm -pthread
ifeq ($(MSYSTEM),UCRT64)
RR_LIBS += -lws2_32
endif
ifeq ($(WITH_RTP),true)
RR_CFLAGS += -DRR_HAVE_SRTP=1 $(shell $(PKG_CONFIG) --cflags libsrtp2)
RR_LIBS += $(shell $(PKG_CONFIG) --libs libsrtp2)
endif
ifeq ($(MSYSTEM),UCRT64)
REAL_LIB := $(BUILD_DIR)/librrprotocol.dll
SONAME := librrprotocol.dll
IMPORT_LIB := $(BUILD_DIR)/librrprotocol.dll.a
else ifeq ($(DARWIN_HOST),Darwin)
REAL_LIB := $(BUILD_DIR)/librrprotocol.$(SOVERSION).dylib
SONAME := librrprotocol.$(SOVERSION).dylib
else
REAL_LIB := $(BUILD_DIR)/librrprotocol.so.$(SOVERSION).$(VERSION)
SONAME := librrprotocol.so.$(SOVERSION)
endif
PC_FILE := $(BUILD_DIR)/librrprotocol.pc

.PHONY: all test tests install uninstall clean distclean deb src-deb source-deb
all: check-boundary $(REAL_LIB) $(PC_FILE)

# Native Windows uses copies rather than symlinks; refresh them when a
# public header changes so incremental builds cannot compile stale APIs.
$(BUILD_DIR)/include/librrprotocol $(BUILD_DIR)/generated/build_config.h &: $(PUBLIC_HEADERS)
	@mkdir -p $(BUILD_DIR)/include $(BUILD_DIR)/generated
ifeq ($(MSYSTEM),UCRT64)
	@mkdir -p $(BUILD_DIR)/include/librrprotocol
	@cp -f -- ./*.h $(BUILD_DIR)/include/librrprotocol/
else
	@ln -sfn ../.. $(BUILD_DIR)/include/librrprotocol
endif
	@printf '%s\n' '/* Standalone librrprotocol build configuration. */' \
	    '#ifndef RR_PROTOCOL_BUILD_CONFIG_H' '#define RR_PROTOCOL_BUILD_CONFIG_H' \
	    '#define $(if $(filter UCRT64,$(MSYSTEM)),HOST_WINDOWS,HOST_POSIX) 1' '#endif' > $(BUILD_DIR)/generated/build_config.h

$(BUILD_DIR)/objects/%.o: %.c GNUmakefile | $(BUILD_DIR)/include/librrprotocol $(BUILD_DIR)/generated/build_config.h
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(RR_CFLAGS) $(CFLAGS) -fPIC -MMD -MP -c -o $@ $<

-include $(OBJECTS:.o=.d)

$(REAL_LIB): $(OBJECTS) sources.mk GNUmakefile
ifeq ($(MSYSTEM),UCRT64)
	$(CC) $(LDFLAGS) -shared -Wl,--out-implib,$(IMPORT_LIB) -o $@ $(OBJECTS) $(RR_LIBS)
else ifeq ($(DARWIN_HOST),Darwin)
	$(CC) $(LDFLAGS) -dynamiclib -Wl,-install_name,@rpath/$(SONAME) -o $@ $(OBJECTS) $(RR_LIBS)
	ln -sfn $(notdir $@) $(BUILD_DIR)/librrprotocol.dylib
else
	$(CC) $(LDFLAGS) -shared -Wl,-soname,$(SONAME) -o $@ $(OBJECTS) $(RR_LIBS)
	ln -sfn $(notdir $@) $(BUILD_DIR)/$(SONAME)
	ln -sfn $(SONAME) $(BUILD_DIR)/librrprotocol.so
endif

$(PC_FILE): GNUmakefile
	@mkdir -p $(BUILD_DIR)
	@printf '%s\n' 'prefix=$(PREFIX)' 'libdir=$(LIBDIR)' 'includedir=$(INCLUDEDIR)' '' \
	    'Name: librrprotocol' 'Description: RustyRig wire protocol library' \
	    'Version: $(VERSION)' 'Requires.private: librustyaxe glib-2.0 gio-2.0 openssl' \
	    'Libs: -L$${libdir} -lrrprotocol' 'Libs.private: -largon2' 'Cflags: -I$${includedir}' > $@

test tests: all
ifeq ($(DARWIN_HOST),Darwin)
	@otool -D $(REAL_LIB) | grep -q "$(SONAME)"
	@test -L $(BUILD_DIR)/librrprotocol.dylib
else
	@readelf -d $(REAL_LIB) | grep -q "SONAME.*$(SONAME)"
	@test -L $(BUILD_DIR)/$(SONAME)
endif
	@test -f $(PC_FILE)
	@grep -Fqx 'Libs: -L$${libdir} -lrrprotocol' $(PC_FILE)
	@grep -Fqx 'Cflags: -I$${includedir}' $(PC_FILE)
	@echo "Protocol shared library, SONAME and pkg-config metadata verified."
	@bash tests/test_wire.sh
	$(CC) $(CPPFLAGS) $(RR_CFLAGS) $(CFLAGS) -o $(BUILD_DIR)/test-file-transfer-wire tests/file_transfer_wire.c -L$(BUILD_DIR) -Wl,-rpath,$(abspath $(BUILD_DIR)) -lrrprotocol
	$(BUILD_DIR)/test-file-transfer-wire
	$(CC) $(CPPFLAGS) $(RR_CFLAGS) $(CFLAGS) -o $(BUILD_DIR)/test-spectrum-wire tests/spectrum_wire.c -L$(BUILD_DIR) -Wl,-rpath,$(abspath $(BUILD_DIR)) -lrrprotocol
	$(BUILD_DIR)/test-spectrum-wire
	$(CC) $(CPPFLAGS) $(RR_CFLAGS) $(CFLAGS) -o $(BUILD_DIR)/test-catalog-wire tests/catalog_wire.c -L$(BUILD_DIR) -Wl,-rpath,$(abspath $(BUILD_DIR)) -lrrprotocol
	$(BUILD_DIR)/test-catalog-wire
	$(CC) $(CPPFLAGS) $(RR_CFLAGS) $(CFLAGS) -o $(BUILD_DIR)/test-room-voice-codec tests/room_voice_codec.c -L$(BUILD_DIR) -Wl,-rpath,$(abspath $(BUILD_DIR)) -lrrprotocol
	$(BUILD_DIR)/test-room-voice-codec

install: all
ifeq ($(MSYSTEM),UCRT64)
	install -Dm755 $(REAL_LIB) "$(DESTDIR)$(PREFIX)/bin/$(SONAME)"
	install -Dm644 $(IMPORT_LIB) "$(DESTDIR)$(LIBDIR)/$(notdir $(IMPORT_LIB))"
else ifeq ($(DARWIN_HOST),Darwin)
	install -Dm755 $(REAL_LIB) "$(DESTDIR)$(LIBDIR)/$(notdir $(REAL_LIB))"
	ln -sfn $(notdir $(REAL_LIB)) "$(DESTDIR)$(LIBDIR)/librrprotocol.dylib"
else
	install -Dm755 $(REAL_LIB) "$(DESTDIR)$(LIBDIR)/$(notdir $(REAL_LIB))"
	ln -sfn $(notdir $(REAL_LIB)) "$(DESTDIR)$(LIBDIR)/$(SONAME)"
	ln -sfn $(SONAME) "$(DESTDIR)$(LIBDIR)/librrprotocol.so"
endif
	install -d "$(DESTDIR)$(INCLUDEDIR)/librrprotocol"
	@for h in $(PUBLIC_HEADERS); do install -m644 "$$h" "$(DESTDIR)$(INCLUDEDIR)/librrprotocol/$$h"; done
	install -m644 $(BUILD_DIR)/generated/build_config.h "$(DESTDIR)$(INCLUDEDIR)/librrprotocol/build_config.h"
	install -Dm644 $(PC_FILE) "$(DESTDIR)$(LIBDIR)/pkgconfig/librrprotocol.pc"

uninstall:
ifeq ($(MSYSTEM),UCRT64)
	rm -f "$(DESTDIR)$(PREFIX)/bin/$(SONAME)" "$(DESTDIR)$(LIBDIR)/$(notdir $(IMPORT_LIB))" "$(DESTDIR)$(LIBDIR)/pkgconfig/librrprotocol.pc"
else ifeq ($(DARWIN_HOST),Darwin)
	rm -f "$(DESTDIR)$(LIBDIR)/$(notdir $(REAL_LIB))" "$(DESTDIR)$(LIBDIR)/librrprotocol.dylib" "$(DESTDIR)$(LIBDIR)/pkgconfig/librrprotocol.pc"
else
	rm -f "$(DESTDIR)$(LIBDIR)/$(notdir $(REAL_LIB))" "$(DESTDIR)$(LIBDIR)/$(SONAME)" "$(DESTDIR)$(LIBDIR)/librrprotocol.so" "$(DESTDIR)$(LIBDIR)/pkgconfig/librrprotocol.pc"
endif
	@for h in $(PUBLIC_HEADERS); do rm -f "$(DESTDIR)$(INCLUDEDIR)/librrprotocol/$$h"; done
	rm -f "$(DESTDIR)$(INCLUDEDIR)/librrprotocol/build_config.h"
	-rmdir "$(DESTDIR)$(INCLUDEDIR)/librrprotocol"

clean:
	rm -rf "$(BUILD_DIR)"

distclean: clean debclean

.PHONY: debclean
debclean:
	sh debian/clean-generated.sh

deb:
	dpkg-buildpackage $(if $(filter 1,$(RRPK_INCREMENTAL_PACKAGE)),-nc,) -b -us -uc
	sh debian/clean-generated.sh

src-deb source-deb:
	@git rev-parse --is-inside-work-tree >/dev/null 2>&1 && git diff --quiet && git diff --cached --quiet || { echo "Commit tracked changes before source packaging" >&2; exit 1; }
	@v=$$(dpkg-parsechangelog -S Version | sed 's/-[^-]*$$//'); \
	 git archive --format=tar --prefix="librrprotocol-$$v/" HEAD -- . ':!debian' | gzip -n > "../librrprotocol_$$v.orig.tar.gz"
	dpkg-buildpackage -S -us -uc
