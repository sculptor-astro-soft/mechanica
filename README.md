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

![Mechanica 0.1 en desarrollo: el resumen de una corrida](docs/captura.png)

## Estado (0.1 en desarrollo)

- **Motor** (`core/`, sin GTK, portado de Orbit Lab y probado con `make test`):
  - **IAS15** (Rein & Spiegel 2015), de orden 15 y paso adaptativo, hacia adelante y hacia atrás.
  - **Los planetas** se integran juntos y guardan cada paso como polinomio («salida densa»). Sus estados de
    partida salen de VSOP87A y ELP/MPP02, sin red, o de **Horizons** (DE440), con red.
  - **Cada objeto y cada clon** es una partícula sin masa con su propio IAS15 que lee esa salida densa. Las
    partículas se reparten en hilos y el resultado no depende de cuántos se usen.
  - **Fuerzas:** el término post-newtoniano del Sol y las fuerzas no gravitacionales de Marsden–Sekanina–Yeomans
    (A1, A2, A3; Yarkovsky como A2).
  - **Eventos:** encuentros a menos de 3 radios de Hill, con el mínimo refinado; choques con los planetas y el
    Sol; eyección.
  - **Problemas:** **2 cuerpos** (el Sol), **3 cuerpos** (el Sol y un planeta, en órbita circular o real) y
    **N cuerpos** (los perturbadores elegidos; la Tierra y la Luna juntas o por separado).
- **Del JPL:** la órbita de cualquier asteroide o cometa del Small-Body Database, con su **covarianza** y sus
  parámetros no gravitacionales. Se baja con `curl` o `wget`.
- **Clones:** hasta 100 por objeto, de la normal multivariada de la covarianza (con semilla fija) o repartidos a lo
  largo de la línea de variaciones.
- **Época común:** las órbitas que vienen en otra época se llevan al comienzo de la corrida integrándolas con los
  planetas, antes de empezar.
- **Varios objetos por corrida**, cada uno con sus clones.
- **El paso:** Mechanica muestra el paso con el que la corrida sale bien, 1/40 del período orbital más corto
  entre los planetas que se integran y los objetos (el criterio de EVORB y ORBE).
  - Se puede elegir uno más chico, nunca uno más largo.
  - Con IAS15 es el paso máximo: el integrador lo achica solo donde hace falta.
- **Qué se guarda y cada cuánto:** el intervalo de guardado es independiente del paso, pero nunca más fino que él.
  Se elige qué columnas guardar:
  - elementos asteroidales (a e i Ω ω M);
  - elementos cometarios (q e i Ω ω T);
  - posición y velocidad heliocéntricas;
  - la q más baja y la e más alta de cada intervalo;
  - T_J.

  Además se puede guardar la energía del sistema con su error y los elementos de los planetas. El formato es CSV
  o binario de 64 o 32 bits. **Antes de correr se calcula el espacio en disco.**
- **Ventana:**
  - La corrida nueva se arma a la derecha. Para agregar objetos se escribe el número, el nombre o la designación
    y se baja del JPL; un ejemplo lo carga solo.
  - Integrar abre un **proceso aparte** con prioridad baja (`nice`). La ventana muestra el avance, con pausa y
    detener, y se puede cerrar sin cortar la corrida.
  - La pestaña **Corridas** tiene una ficha por integración, agrupada por objeto, familia o fecha, con su estado.
  - **Resumen** muestra lo que pasó con cada objeto y sus clones, los encuentros y el más cercano, el error de
    energía y el espacio usado.
- Presentación, ícono, barra de herramientas, visión nocturna (V o F12), pantalla completa (P o F11), F1 con las
  teclas y los cuatro idiomas de la familia (Preferencias → Idioma).

Lo próximo de la 0.1 son las **gráficas apiladas** de los elementos contra el tiempo. En la 0.2 vienen los
**integradores simplécticos** para 10⁵–10⁶ años, escritos desde los artículos:
- Wisdom–Holman;
- un híbrido al estilo de EVORB (Fernández, Gallardo y Brunini 2002), con Bulirsch–Stoer en los encuentros;
- RMVS3 como en SWIFT (Levison y Duncan 1994);
- el cambio de Chambers (1999) de Mercury.

La hoja de ruta completa está en [`docs/DISENO.md`](docs/DISENO.md).

## Línea de comandos

```
mechanica --examples                          # los ejemplos para estudiantes
mechanica --new 1P 2P --years -2000 --clones 20 --every 30 --save com,xyz,ext
                                              # baja las órbitas del JPL, arma la corrida y la integra
mechanica --new 3753 --problem 3 --planet earth --years 3000
                                              # problema restringido circular: el Sol, la Tierra y Cruithne
mechanica --new 99942 --clones 50 --moon --horizons --estimate
                                              # solo arma run.json y dice cuánto ocuparía
mechanica --run carpeta/run.json              # integra (o vuelve a integrar) una corrida guardada
mechanica --elements 1.0 0.9 17 30 60 5       # estado heliocéntrico desde a e i Ω ω M (grados)
mechanica carpeta                             # abre la ventana con esa corrida
```

`mechanica --help` muestra todas las opciones (`--step`, `--every`, `--save`, `--format`, `--planets`, `--real`,
`--lov`, `--threads`…). Ctrl+C detiene una corrida y deja guardado lo integrado.

## Datos

```
~/.config/mechanica/desktop.ini         preferencias y lo último de «corrida nueva»
~/.local/share/mechanica/runs/FECHA-OBJETO/
    run.json        la corrida completa (órbitas y covarianzas incluidas): se puede repetir con --run
    p0000.csv …     una por partícula (el objeto nominal y después sus clones), con las columnas elegidas
    encounters.csv  cada encuentro: cuerpo, fecha, distancia mínima, velocidad relativa, órbita antes y después
    energy.csv      energía del sistema y su error relativo en cada muestra
    planets.csv     elementos y estado de los planetas (si se pidió)
    summary.json    el destino de cada partícula, sus encuentros, el error de energía y las columnas
    status          el avance mientras corre (lo lee la ventana)
```

Los nombres de las columnas, las claves y los números de los archivos no se traducen. Los binarios son filas de
`float64` (o el tiempo en `float64` y el resto en `float32`), con las columnas que dice `summary.json`.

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

- Motor portado de Orbit Lab (`nbody-android`, Sculptor Astro Soft), escrito desde los artículos: IAS15 (Rein &
  Spiegel 2015, MNRAS 446, 1424), fuerzas no gravitacionales (Marsden, Sekanina y Yeomans 1973). Masas de DE440
  (Park et al. 2021, AJ 161, 105). VSOP87A (Bretagnon y Francou 1988) y ELP/MPP02 (Chapront y Francou 2003),
  truncadas para 1900–2100, en `data/ephem/`.
- Fuentes de la presentación: Marcellus SC y EB Garamond (SIL Open Font License, ver `data/fonts`).
- Módulos comunes de la familia (iguales en todas las apps): `src/splash.*` y `src/splash_img.h` (el medallón de
  `art/splash/`, compilado con `tools/png2c.py`), `src/i18n.*` y `core/gettext.h`, `src/app_icon.*` y
  `src/app_icon_img.h` (la constelación de Sculptor, `art/icon/`), `src/sculptor_icons.*` (la barra).
- El medallón es el problema restringido de tres cuerpos en el sistema rotante: curvas de velocidad cero, los cinco
  puntos de Lagrange y una órbita de renacuajo integrada alrededor de L4 (`tools/splash_art_mechanica.py`).

## Licencia

Por decidir (ver `docs/DISENO.md`). © 2026 Sculptor Astro Soft.
