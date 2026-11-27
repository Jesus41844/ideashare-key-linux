PREFIX ?= /usr
LIBDIR ?= $(PREFIX)/lib/ideashare-key
XDG_OUTPUT_XML ?= $(shell pkg-config --variable=pkgdatadir wayland-protocols)/unstable/xdg-output/xdg-output-unstable-v1.xml

# El preload se carga dentro del glibc 2.34 que trae la app de Huawei: sin
# FORTIFY, para no depender de símbolos __*_chk más nuevos.
PRELOAD_CFLAGS := -O2 -fPIC -Wall -Wextra -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0
CAPTURE_CFLAGS := $(CFLAGS) -Wall -Wextra

PROTO_GEN := wlr-screencopy-unstable-v1-client-protocol.h wlr-screencopy-unstable-v1-protocol.c \
             xdg-output-unstable-v1-client-protocol.h xdg-output-unstable-v1-protocol.c

all: ideashare-capture ideashare-preload.so

wlr-screencopy-unstable-v1-client-protocol.h: wlr-screencopy-unstable-v1.xml
	wayland-scanner client-header $< $@
wlr-screencopy-unstable-v1-protocol.c: wlr-screencopy-unstable-v1.xml
	wayland-scanner private-code $< $@
xdg-output-unstable-v1-client-protocol.h: $(XDG_OUTPUT_XML)
	wayland-scanner client-header $< $@
xdg-output-unstable-v1-protocol.c: $(XDG_OUTPUT_XML)
	wayland-scanner private-code $< $@

ideashare-capture: ideashare-capture.c ideashare-frame.h $(PROTO_GEN)
	$(CC) $(CAPTURE_CFLAGS) -o $@ ideashare-capture.c \
		wlr-screencopy-unstable-v1-protocol.c xdg-output-unstable-v1-protocol.c \
		$(LDFLAGS) $$(pkg-config --cflags --libs wayland-client x11 xrandr)

ideashare-preload.so: ideashare-preload.c ideashare-frame.h
	$(CC) $(PRELOAD_CFLAGS) -shared -o $@ ideashare-preload.c -Wl,-z,now

# Comprueba que el preload no pida símbolos de glibc más nuevos que 2.34
check: ideashare-preload.so
	@max=$$(objdump -T ideashare-preload.so | grep -oE 'GLIBC_[0-9.]+' | sort -Vu | tail -1); \
	echo "preload: versión máxima de glibc requerida $$max"; \
	[ "$$(printf '%s\nGLIBC_2.34\n' "$$max" | sort -V | tail -1)" = GLIBC_2.34 ]

install: all
	install -Dm755 ideashare-capture $(DESTDIR)$(LIBDIR)/ideashare-capture
	install -Dm755 ideashare-preload.so $(DESTDIR)$(LIBDIR)/ideashare-preload.so

clean:
	rm -f ideashare-capture ideashare-preload.so $(PROTO_GEN)

.PHONY: all check install clean
