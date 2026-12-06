#!/bin/sh
# uninstall.sh — desinstala Mechanica: borra todo lo que puso «make install» y pregunta si se borran también los
# archivos del usuario (preferencias e integraciones).  Ver ./uninstall.sh --help.
#
# Sh de POSIX (corre con el bash de Slackware, el dash de Debian y el sh de los BSD).
# Copyright (C) 2026 Santiago Roland, Sculptor Astro Soft. GPL v3 o posterior.

APP=mechanica
PREFIX=
DATA=ask                # ask | yes | no: los archivos del usuario
CONFIRM=1

say()  { printf '%s\n' "$*"; }
die()  { printf 'uninstall.sh: %s\n' "$*" >&2; exit 1; }

usage() {
    cat <<'EOF'
Uso: ./uninstall.sh [opciones]
     (o, sin las fuentes: /usr/local/share/mechanica/uninstall.sh)

Desinstala Mechanica: el programa, sus datos (efemérides, catálogo, fuentes), las traducciones,
el ícono, la entrada del menú y la documentación. Después pregunta si se borran también tus
archivos: las preferencias (~/.config/mechanica) y las integraciones guardadas
(~/.local/share/mechanica).

  ./uninstall.sh                        busca dónde está instalado y pregunta
  ./uninstall.sh --prefix=$HOME/.local  lo instalado en tu carpeta

Opciones:
  --prefix=DIR      dónde está instalado (por omisión, donde esté el comando mechanica,
                    o /usr/local)
  --purge           borrar también tus archivos, sin preguntar
  --keep-data       conservar tus archivos, sin preguntar
  -y, --yes         no pedir confirmación para desinstalar el programa
  -h, --help        esta ayuda

El idioma de la suite (~/.config/sculptor-astro-soft) no se toca: lo usan las demás apps.
Si el PREFIX no se puede escribir, usa sudo (o corré el script como root).
EOF
}

# ---------------------------------------------------------------- argumentos
while [ $# -gt 0 ]; do
    case $1 in
        --prefix=*) PREFIX=${1#--prefix=} ;;
        --prefix)   shift; [ $# -gt 0 ] || die "falta el directorio de --prefix"; PREFIX=$1 ;;
        --purge)    DATA=yes ;;
        --keep-data) DATA=no ;;
        -y|--yes)   CONFIRM=0 ;;
        -h|--help)  usage; exit 0 ;;
        *)          die "no conozco la opción «$1» (ver --help)" ;;
    esac
    shift
done

# Pregunta sí o no (por omisión no). Lee de la terminal aunque la entrada venga de otro lado.
ask() {
    printf '%s [s/N] ' "$1"
    ans=
    { read -r ans < /dev/tty; } 2>/dev/null || read -r ans
    case $ans in s|S|si|SI|sí|Sí|y|Y|yes) return 0 ;; *) return 1 ;; esac
}

# ---------------------------------------------------------------- dónde está instalado
if [ -z "$PREFIX" ]; then
    bin=$(command -v $APP 2>/dev/null)
    case $bin in
        */bin/$APP) PREFIX=${bin%/bin/$APP} ;;
        *)          PREFIX=/usr/local ;;
    esac
fi
PREFIX=${PREFIX%/}
SHARE=$PREFIX/share

# Lo que instala «make install» (ver el Makefile).
FILES=
add() { [ -e "$1" ] && FILES="$FILES
$1"; }
add "$PREFIX/bin/$APP"
add "$SHARE/$APP"
for f in "$SHARE"/locale/*/LC_MESSAGES/$APP.mo; do add "$f"; done
add "$SHARE/applications/$APP.desktop"
for f in "$SHARE"/icons/hicolor/*/apps/$APP.png "$SHARE/icons/hicolor/scalable/apps/$APP.svg"; do add "$f"; done
add "$SHARE/doc/$APP"

# ---------------------------------------------------------------- los archivos del usuario
# Corrido con sudo, $HOME puede ser el de root: los archivos son los de quien llamó a sudo.
UHOME=$HOME
if [ "$(id -u)" -eq 0 ] && [ -n "${SUDO_USER:-}" ] && [ "$SUDO_USER" != root ]; then
    UHOME=$(eval echo "~$SUDO_USER")
    CONF=$UHOME/.config/$APP
    UDATA=$UHOME/.local/share/$APP
else
    CONF=${XDG_CONFIG_HOME:-$UHOME/.config}/$APP
    UDATA=${XDG_DATA_HOME:-$UHOME/.local/share}/$APP
fi
USERFILES=
[ -e "$CONF" ] && USERFILES=1
[ -e "$UDATA" ] && USERFILES=1

if [ -z "$FILES" ] && [ -z "$USERFILES" ]; then
    say "No encontré Mechanica en $PREFIX ni archivos tuyos. Si está en otro lado: --prefix=DIR."
    exit 0
fi

# Una integración en curso escribe en ~/.local/share/mechanica: mejor no borrar debajo de ella.
if command -v pgrep >/dev/null 2>&1 && pgrep -x $APP >/dev/null 2>&1; then
    die "Mechanica está abierta o integrando. Cerrala (o detené la integración) y volvé a correr el script."
fi

# ---------------------------------------------------------------- el programa
if [ -n "$FILES" ]; then
    say "Se va a borrar Mechanica de $PREFIX:"
    printf '%s\n' "$FILES" | sed '/^$/d; s/^/  /'
    if [ $CONFIRM -eq 1 ] && ! ask "¿Desinstalar?"; then
        say "No se borró nada."
        exit 0
    fi
    # sin permiso de escritura en el PREFIX, con sudo
    SUDO=
    if [ ! -w "$SHARE" ] && [ "$(id -u)" -ne 0 ]; then
        command -v sudo >/dev/null 2>&1 || die "no puedo escribir en $PREFIX: corré el script como root"
        SUDO=sudo
    fi
    printf '%s\n' "$FILES" | sed '/^$/d' | while IFS= read -r f; do $SUDO rm -rf "$f" || exit 1; done ||
        die "no se pudo borrar todo"
    # las carpetas de los íconos que quedaron vacías, y la caché del tema (como hace make install)
    for d in "$SHARE"/icons/hicolor/*/apps; do [ -d "$d" ] && $SUDO rmdir "$d" 2>/dev/null; done
    if [ -f "$SHARE/icons/hicolor/index.theme" ] || [ -f "$SHARE/icons/hicolor/icon-theme.cache" ]; then
        command -v gtk-update-icon-cache >/dev/null 2>&1 && $SUDO gtk-update-icon-cache -q -f -t "$SHARE/icons/hicolor"
    fi
    say "Mechanica desinstalada."
fi

# ---------------------------------------------------------------- tus archivos
if [ -n "$USERFILES" ]; then
    n=0
    [ -d "$UDATA/runs" ] && n=$(find "$UDATA/runs" -mindepth 1 -maxdepth 1 -type d | wc -l | tr -d ' ')
    say ""
    say "Tus archivos de Mechanica:"
    [ -e "$CONF" ] && say "  $CONF   (preferencias)"
    [ -e "$UDATA" ] && say "  $UDATA   ($n integraciones guardadas, $(du -sh "$UDATA" 2>/dev/null | awk '{print $1}'))"
    case $DATA in
        yes) del=1 ;;
        no)  del=0 ;;
        *)   if ask "¿Borrarlos también? No se puede deshacer."; then del=1; else del=0; fi ;;
    esac
    if [ $del -eq 1 ]; then
        rm -rf "$CONF" "$UDATA" && say "Tus archivos se borraron."
    else
        say "Tus archivos quedan donde están."
    fi
fi
exit 0
