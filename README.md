# Mechanica

*Orbits, integrated over the ages*

**Mechanica** es la app de mecánica celeste de [Sculptor Astro Soft](https://github.com/sculptor-astro-soft) para el
escritorio Unix: integración numérica de 2, 3 y N cuerpos (asteroides, cometas y planetas) con clones sacados de la
covarianza del JPL, encuentros cercanos y resonancias. Es la versión de escritorio de **Orbit Lab**
(`nbody-android`), con el diseño de la familia de escritorio.

Es una herramienta teórica: integra y analiza. Las efemérides de la noche, los eclipses y las ocultaciones van en
**Ephemerides**. Está pensada para aficionados, para estudiantes de liceo y de los primeros años de facultad, y
para investigar en dinámica de cometas.

Está escrita en C con GTK2 y Cairo. Compila en Slackware 15.0 (también de 32 bits) y en cualquier Linux o BSD con
GTK 2.24.

![Mechanica 0.1 en desarrollo: el ejemplo de Cruithne y el esquema de las órbitas de los perturbadores](docs/captura.png)

## Estado (0.1 en desarrollo)

Esta es la base de la 0.1: la ventana de la familia y el comienzo del motor.

- **Ventana**: a la izquierda las pestañas **Corridas** (una ficha por integración) y **Objetos** (los ejemplos para
  estudiantes con búsqueda; el catálogo del MPC por familias y las órbitas propias llegan en la 0.2). En el centro
  los resultados en cinco pestañas: **Resumen**, **Gráficas**, **Órbitas**, **Resonancias** y **Encuentros**. A la
  derecha la **corrida nueva**: objeto, clones (hasta 100), perturbadores, Tierra y Luna por separado o su
  baricentro, años hacia adelante o hacia atrás, integrador e hilos. Abajo, el avance de la corrida en curso.
- **Ejemplos**: Apophis (2029), 2024 YR4 (2032), Bennu, 1P/Halley, 2P/Encke, 67P, Cruithne (herradura),
  Kamoʻoalewa (cuasisatélite), Phaethon, Hilda (3:2 con Júpiter), Plutón (3:2 con Neptuno) y ʻOumuamua
  (hiperbólico). Al elegir uno, la corrida nueva toma lo que sugiere.
- **Motor** (`core/`, sin GTK): unidades y masas DE440, elementos ↔ estado para elipses, parábolas e hipérbolas,
  ecuación de Kepler, parámetro de Tisserand. Lo que sigue: IAS15, los planetas (VSOP87A / ELP-MPP02 sin red,
  Horizons con red), clones, encuentros, choques y eyecciones, con las pruebas de Orbit Lab en `make test`.
- Presentación, ícono, barra de herramientas, visión nocturna (V o F12), pantalla completa (P o F11), F1 con las
  teclas y los cuatro idiomas de la familia (Preferencias → Idioma).

La hoja de ruta completa está en [`docs/DISENO.md`](docs/DISENO.md).

## Línea de comandos

```
mechanica --examples                    # los ejemplos para estudiantes
mechanica --elements 1.0 0.9 17 30 60 5 # estado heliocéntrico desde a e i Ω ω M (grados)
mechanica --run corrida.json            # integrar sin ventana (llega con el motor)
mechanica --example 3753 --view 3       # abre la ventana con un ejemplo y una vista (1–5)
```

`--data DIR` usa otra carpeta para las corridas.

## Datos

```
~/.config/mechanica/desktop.ini         preferencias y lo último de «corrida nueva»
~/.local/share/mechanica/runs/          una carpeta por corrida: la entrada en JSON, las muestras y el resumen
```

## Compilar

```
make            # programa
make test       # pruebas del núcleo, sin GTK
make asan       # las mismas con AddressSanitizer y UBSan
make install    # PREFIX=/usr/local; DESTDIR para paquetes. Sin «install -D»: anda con el install de los BSD
```

Hace falta GTK 2.24 (con Cairo y Pango), gettext (`msgfmt`) y un compilador de C99. En Slackware 15.0 está todo.
Hay un SlackBuild en `slackware/`.

### Debian y Ubuntu

GTK 2 sigue en los repositorios (Debian 12 y 13, Ubuntu 22.04 y 24.04). Hacen falta el compilador, `pkg-config`,
los archivos de desarrollo de GTK 2 (que traen también los de GLib, Cairo, Pango y Fontconfig), `gettext`, que
compila las traducciones, y `curl`, con el que se bajan las órbitas del JPL y el catálogo del MPC:

```sh
sudo apt install build-essential pkg-config libgtk2.0-dev gettext curl git
git clone https://github.com/sculptor-astro-soft/mechanica.git
cd mechanica
make
make test
sudo make install          # o ./mechanica sin instalar
```

Si falta algo, `make` lo avisa antes de compilar y dice qué paquete instalar. Para comprobarlo a mano:

```sh
pkg-config --modversion gtk+-2.0      # tiene que decir 2.24.x
msgfmt --version                      # viene con gettext
```

Las pruebas (`make test`) no necesitan GTK: alcanza con `build-essential`.

En Fedora: `sudo dnf install gcc make pkgconf-pkg-config gtk2-devel gettext curl`.

## Créditos

- Motor portado de Orbit Lab (`nbody-android`, Sculptor Astro Soft). Masas de DE440 (Park et al. 2021, AJ 161, 105).
- Fuentes de la presentación: Marcellus SC y EB Garamond (SIL Open Font License, ver `data/fonts`).
- Módulos comunes de la familia (iguales en todas las apps): `src/splash.*` y `src/splash_img.h` (el medallón de
  `art/splash/`, compilado con `tools/png2c.py`), `src/i18n.*` y `core/gettext.h`, `src/app_icon.*` y
  `src/app_icon_img.h` (la constelación de Sculptor, `art/icon/`), `src/sculptor_icons.*` (la barra).
- El medallón es el problema restringido de tres cuerpos en el sistema rotante: curvas de velocidad cero, los cinco
  puntos de Lagrange y una órbita de renacuajo integrada alrededor de L4 (`tools/splash_art_mechanica.py`).

## Licencia

Por decidir (ver `docs/DISENO.md`). © 2026 Sculptor Astro Soft.
