# Mechanica — integración numérica de 2, 3 y N cuerpos: asteroides, cometas y planetas.
# GTK 2.24 + Cairo. Compila en Slackware 15.0 (también 32 bits) y en cualquier Linux o BSD con GTK 2.24.
#
#   make            programa
#   make test       pruebas del núcleo (no necesitan GTK)
#   make asan       pruebas con AddressSanitizer y UBSan
#   make install    PREFIX=/usr/local, DESTDIR para paquetes

PREFIX    ?= /usr/local
DATADIR   ?= $(PREFIX)/share/mechanica
LOCALEDIR ?= $(PREFIX)/share/locale
DESTDIR   ?=
CC        ?= cc
CFLAGS    ?= -O2 -g
CFLAGS    += -std=gnu99 -Wall -Wextra -Wno-unused-parameter
# Archivos de más de 2 GB también en sistemas de 32 bits.
CPPFLAGS  += -D_FILE_OFFSET_BITS=64 -D_LARGEFILE_SOURCE
LDLIBS    += -lm -pthread

# Sin los archivos de desarrollo de GTK 2, pkg-config no devuelve nada y el compilador se detiene en
# «glib.h: No such file or directory». Se avisa antes, solo si se compila el programa (las pruebas no usan GTK).
ifneq ($(if $(MAKECMDGOALS),$(filter all mechanica install install-icon,$(MAKECMDGOALS)),si),)
ifneq ($(shell pkg-config --exists gtk+-2.0 2>/dev/null && echo si),si)
$(error Faltan pkg-config o los archivos de desarrollo de GTK 2 (gtk+-2.0). Debian/Ubuntu: sudo apt install build-essential pkg-config libgtk2.0-dev gettext curl ; Fedora: sudo dnf install gcc make pkgconf-pkg-config gtk2-devel gettext ; Slackware 15: vienen con gtk+2)
endif
ifeq ($(shell command -v msgfmt 2>/dev/null),)
$(error Falta msgfmt para compilar las traducciones. Debian/Ubuntu: sudo apt install gettext ; Fedora: sudo dnf install gettext ; Slackware 15: paquete gettext-tools)
endif
endif

GTK_CFLAGS := $(shell pkg-config --cflags gtk+-2.0)
GTK_LIBS   := $(shell pkg-config --libs gtk+-2.0)

# Idiomas: el texto de las fuentes está en español; po/<idioma>.po lo traduce.
LINGUAS = en fr pt
MO      = $(LINGUAS:%=locale/%/LC_MESSAGES/mechanica.mo)
I18N    = -DGETTEXT_PACKAGE='"mechanica"' -DLOCALEDIR='"$(LOCALEDIR)"'

APP  = mechanica
# core/: el motor, sin GTK (portado de Orbit Lab, engine/). Se prueba con make test.
CORE = core/bodies.o core/kepler.o core/presets.o core/json.o core/ias15.o core/ephem.o core/forces.o \
       core/planets.o core/particle.o core/orbit.o core/run.o core/runfile.o core/resonance.o
SRC  = src/settings.o src/cli.o src/dialogs.o src/splash.o src/app_icon.o src/about.o src/sculptor_icons.o src/mc_icons.o src/i18n.o src/runpanel.o src/app.o \
       src/rundata.o src/draw.o src/catalog.o src/plotview.o src/orbitview.o src/rotview.o src/resview.o src/encview.o \
       src/views.o src/cpugraph.o src/refs.o

all: $(APP) $(MO)

$(APP): $(CORE) $(SRC)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(GTK_LIBS) $(LDLIBS)

core/%.o: core/%.c core/*.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(I18N) -c -o $@ $<

src/%.o: src/%.c src/*.h core/*.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -Wno-deprecated-declarations -DDATADIR='"$(DATADIR)"' $(I18N) $(GTK_CFLAGS) -c -o $@ $<

locale/%/LC_MESSAGES/mechanica.mo: po/%.po
	@mkdir -p $(dir $@)
	msgfmt -c -o $@ $<

# po/mechanica.pot desde las fuentes, y las traducciones al día con él
pot:
	xgettext --from-code=UTF-8 -k_ -kN_ -kC_:1c,2 -kngettext:1,2 --add-comments=TRANSLATORS: --package-name=Mechanica \
	  --msgid-bugs-address=https://github.com/sculptor-astro-soft/mechanica/issues -o po/mechanica.pot core/*.c src/*.c
update-po: pot
	for l in $(LINGUAS); do msgmerge -q --backup=none -U po/$$l.po po/mechanica.pot; msgattrib --no-obsolete -o po/$$l.po po/$$l.po; done

tests/test_core: tests/test_core.c $(CORE:.o=.c) core/*.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ tests/test_core.c $(CORE:.o=.c) $(LDLIBS)

test: tests/test_core
	./tests/test_core

asan:
	$(CC) $(CPPFLAGS) -std=gnu99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
	    -o tests/test_core_asan tests/test_core.c $(CORE:.o=.c) -lm -pthread
	./tests/test_core_asan

# Sin «install -D» (GNU): así también anda con el install de los BSD.
SHARE = $(DESTDIR)$(PREFIX)/share
install: $(APP) $(MO)
	mkdir -p $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(DATADIR)/themes $(DESTDIR)$(DATADIR)/fonts $(DESTDIR)$(DATADIR)/ephem $(DESTDIR)$(DATADIR)/catalog \
	  $(SHARE)/applications $(SHARE)/doc/mechanica
	install -m 755 $(APP) $(DESTDIR)$(PREFIX)/bin/$(APP)
	install -m 644 data/themes/classic.gtkrc $(DESTDIR)$(DATADIR)/themes/
	install -m 644 data/fonts/* $(DESTDIR)$(DATADIR)/fonts/
	install -m 644 data/ephem/* $(DESTDIR)$(DATADIR)/ephem/
	install -m 644 data/catalog/* $(DESTDIR)$(DATADIR)/catalog/
	install -m 755 uninstall.sh $(DESTDIR)$(DATADIR)/
	for l in $(LINGUAS); do mkdir -p $(DESTDIR)$(LOCALEDIR)/$$l/LC_MESSAGES; \
	  install -m 644 locale/$$l/LC_MESSAGES/mechanica.mo $(DESTDIR)$(LOCALEDIR)/$$l/LC_MESSAGES/; done
	install -m 644 mechanica.desktop $(SHARE)/applications/
	# El ícono de la app (el dibujo del medallón, art/icon), en el tema hicolor.
	for s in 16 22 24 32 48 64 128 256; do if [ -f art/icon/mechanica-$$s.png ]; then \
	  mkdir -p $(SHARE)/icons/hicolor/$${s}x$${s}/apps; \
	  install -m 644 art/icon/mechanica-$$s.png $(SHARE)/icons/hicolor/$${s}x$${s}/apps/mechanica.png; fi; done
	mkdir -p $(SHARE)/icons/hicolor/scalable/apps
	install -m 644 art/icon/mechanica.svg $(SHARE)/icons/hicolor/scalable/apps/
# si ya hay una caché de íconos en este PREFIX, se rehace: con una caché vieja el menú no ve el ícono nuevo
	if [ -z "$(DESTDIR)" ] && { [ -f $(PREFIX)/share/icons/hicolor/index.theme ] || \
	     [ -f $(PREFIX)/share/icons/hicolor/icon-theme.cache ]; }; then \
	  gtk-update-icon-cache -q -f -t $(PREFIX)/share/icons/hicolor || true; fi
	install -m 644 README.md docs/DISENO.md $(SHARE)/doc/mechanica/

# Lo mismo que uninstall.sh, sin preguntar y sin tocar los archivos del usuario.
uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(APP) $(SHARE)/applications/mechanica.desktop
	for l in $(LINGUAS); do rm -f $(DESTDIR)$(LOCALEDIR)/$$l/LC_MESSAGES/mechanica.mo; done
	for s in 16 22 24 32 48 64 128 256; do rm -f $(SHARE)/icons/hicolor/$${s}x$${s}/apps/mechanica.png; done
	rm -f $(SHARE)/icons/hicolor/scalable/apps/mechanica.svg
	rm -rf $(DESTDIR)$(DATADIR) $(SHARE)/doc/mechanica
	if [ -z "$(DESTDIR)" ] && { [ -f $(PREFIX)/share/icons/hicolor/index.theme ] || \
	     [ -f $(PREFIX)/share/icons/hicolor/icon-theme.cache ]; }; then \
	  gtk-update-icon-cache -q -f -t $(PREFIX)/share/icons/hicolor || true; fi

clean:
	rm -rf locale
	rm -f $(APP) core/*.o src/*.o tests/test_core tests/test_core_asan

# Redibuja art/icon y src/app_icon_img.h desde el medallón (necesita rsvg-convert)
icon:
	python3 tools/app_icon.py art/splash/mechanica.svg mechanica art/icon && mv art/icon/app_icon_img.h src/

.PHONY: icon all test asan install uninstall clean pot update-po
