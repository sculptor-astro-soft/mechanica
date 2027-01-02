# Mechanica — integración numérica de 2, 3 y N cuerpos: asteroides, cometas y planetas.
# GTK 2.24 + Cairo. Compila en Slackware 15.0 (también 32 bits) y en cualquier Linux o BSD con GTK 2.24.
#
#   make            programa
#   make test       pruebas del núcleo (no necesitan GTK)
#   make asan       pruebas con AddressSanitizer y UBSan
#   make install    PREFIX=/usr/local, DESTDIR para paquetes
#   make windows    el programa para Windows 7 en adelante, desde Linux (ver más abajo)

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
# FreeBSD y los otros BSD: gettext está en los paquetes (LOCALBASE), no en el sistema
include tools/sas-bsd.mk
CFLAGS    += $(SAS_CPPFLAGS)
LDLIBS    += $(SAS_LIBS)

# Sin los archivos de desarrollo de GTK 2, pkg-config no devuelve nada y el compilador se detiene en
# «glib.h: No such file or directory». Se avisa antes, solo si se compila el programa (las pruebas no usan GTK).
ifneq ($(if $(MAKECMDGOALS),$(filter all mechanica install install-icon,$(MAKECMDGOALS)),si),)
ifneq ($(shell pkg-config --exists gtk+-2.0 2>/dev/null && echo si),si)
$(error Faltan pkg-config o los archivos de desarrollo de GTK 2 (gtk+-2.0). Debian/Ubuntu: sudo apt install build-essential pkg-config libgtk2.0-dev gettext curl ; Fedora: sudo dnf install gcc make pkgconf-pkg-config gtk2-devel gettext ; FreeBSD: pkg install gtk2 pkgconf gettext-tools gmake ; Slackware 15: vienen con gtk+2)
endif
ifeq ($(shell command -v msgfmt 2>/dev/null),)
$(error Falta msgfmt para compilar las traducciones. Debian/Ubuntu: sudo apt install gettext ; Fedora: sudo dnf install gettext ; FreeBSD: pkg install gtk2 pkgconf gettext-tools gmake ; Slackware 15: paquete gettext-tools)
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
CORE += core/sas_compat.o

SRC  = src/settings.o src/cli.o src/dialogs.o src/splash.o src/app_icon.o src/about.o src/help.o src/sculptor_icons.o src/mc_icons.o src/i18n.o src/runpanel.o src/app.o \
       src/rundata.o src/draw.o src/catalog.o src/plotview.o src/orbitview.o src/rotview.o src/resview.o src/encview.o \
       src/views.o src/cpugraph.o src/refs.o

all: $(APP) $(MO)

$(APP): $(CORE) $(SRC)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(GTK_LIBS) $(LDLIBS)

core/%.o: core/%.c core/*.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(I18N) -c -o $@ $<

# La guía de uso (docs/ayuda/*.txt) va dentro del programa: ver src/help.h.
src/help_text.h: docs/ayuda/*.txt tools/make_help.sh
	sh tools/make_help.sh src/help_text.h

src/dialogs.o: src/help_text.h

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
	$(CC) $(CPPFLAGS) $(SAS_CPPFLAGS) -std=gnu99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
	    -o tests/test_core_asan tests/test_core.c $(CORE:.o=.c) -lm -pthread $(SAS_LIBS)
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

# Lo instalado, sin preguntar y sin tocar los archivos del usuario (para eso, ./uninstall.sh).
# Con un PREFIX en la carpeta personal, deja la carpeta de datos si también tiene archivos del usuario.
uninstall:
	sh uninstall.sh --prefix $(DESTDIR)$(PREFIX) --keep-data --yes

# ---------------------------------------------------------------- Windows
# Desde Linux, con MinGW-w64 y la pila de GTK2 para Windows 7 que arma observatorium/windows/build-deps.sh:
#   make windows WINROOT=…/observatorium/windows/build/i686/root
# Deja en build-win/ mechanica.exe, las pruebas (build-win/tests/) y las traducciones. El zip con todo lo
# que hace falta para abrirlo (DLL, tema, fuentes) lo arma observatorium/windows/make-app.sh.
# core/sas_compat.h entra en todos los archivos con -include: lo de Windows no ensucia el código común.
# -Wno-format: GCC revisa los formatos con las reglas de msvcrt (sin %zu), pero GLib y libintl usan su propio
# printf, que sí los entiende; los formatos ya los revisa la compilación de Linux.
WINHOST ?= i686-w64-mingw32
WINROOT ?=
WB      := build-win
WPKG     = PKG_CONFIG_LIBDIR=$(WINROOT)/lib/pkgconfig PKG_CONFIG_PATH= PKG_CONFIG_SYSROOT_DIR= pkg-config
WCC      = $(WINHOST)-gcc
WCFLAGS  = -O2 -g -fno-omit-frame-pointer -std=gnu99 -D_FILE_OFFSET_BITS=64 -D_WIN32_WINNT=0x0601 -DWINVER=0x0601 \
           -D__USE_MINGW_ANSI_STDIO=1 -mms-bitfields $(if $(filter i686%,$(WINHOST)),-march=i686 -msse2 -mfpmath=sse) \
           -Wall -Wextra -Wno-unused-parameter -Wno-format -DGETTEXT_PACKAGE='"mechanica"' -DLOCALEDIR='"share/locale"' \
           -Icore/winstub -I$(WINROOT)/include -include core/sas_compat.h
WLIBS    = -L$(WINROOT)/lib -Wl,-Bstatic -lpthread -Wl,-Bdynamic -lintl -lz -lgdi32 -lshell32 -lm
WCORE    = $(CORE:%.o=$(WB)/%.o)
WSRC     = $(SRC:%.o=$(WB)/%.o) $(WB)/src/mechanica-rc.o

windows:
	@[ -n "$(WINROOT)" ] && [ -f "$(WINROOT)/lib/pkgconfig/gtk+-2.0.pc" ] || { echo "Falta WINROOT: la pila de \
	observatorium/windows (sh windows/build-deps.sh), por ejemplo WINROOT=…/windows/build/i686/root"; exit 1; }
	@command -v $(WCC) >/dev/null || { echo "Falta $(WCC) (Debian/Ubuntu: apt install gcc-mingw-w64-i686)"; exit 1; }
	$(MAKE) $(WB)/$(APP).exe $(WB)/tests/test_core.exe $(LINGUAS:%=$(WB)/locale/%/LC_MESSAGES/mechanica.mo)

$(WB)/$(APP).exe: $(WCORE) $(WSRC)
	$(WCC) -mwindows -static-libgcc -o $@ $^ $$($(WPKG) --libs gtk+-2.0) $(WLIBS)

$(WB)/tests/test_core.exe: tests/test_core.c $(WCORE)
	@mkdir -p $(dir $@)
	$(WCC) $(WCFLAGS) -static-libgcc -o $@ $^ $(WLIBS)

$(WB)/core/%.o: core/%.c core/*.h
	@mkdir -p $(dir $@)
	$(WCC) $(WCFLAGS) -c -o $@ $<

$(WB)/src/dialogs.o: src/help_text.h

$(WB)/src/%.o: src/%.c src/*.h core/*.h
	@mkdir -p $(dir $@)
	$(WCC) $(WCFLAGS) -Wno-deprecated-declarations $$($(WPKG) --cflags gtk+-2.0) -c -o $@ $<

$(WB)/src/mechanica-rc.o: src/mechanica.rc art/icon/mechanica.ico
	@mkdir -p $(dir $@)
	$(WINHOST)-windres -I. -o $@ $<

$(WB)/locale/%/LC_MESSAGES/mechanica.mo: po/%.po
	@mkdir -p $(dir $@)
	msgfmt -c -o $@ $<

clean:
	rm -rf locale $(WB)
	rm -f $(APP) core/*.o src/*.o tests/test_core tests/test_core_asan

# Redibuja art/icon y src/app_icon_img.h desde el medallón (necesita rsvg-convert)
icon:
	python3 tools/app_icon.py art/splash/mechanica.svg mechanica art/icon && mv art/icon/app_icon_img.h src/

.PHONY: icon all test asan install uninstall clean pot update-po windows
