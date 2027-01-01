# Mechanica

<img src="docs/banner.png" alt="Mechanica: la pantalla con la que arranca" width="600">

*Orbits, integrated over the ages*

**Mechanica** es la app de mecánica celeste para el escritorio (GNU/Linux, BSD y Windows): integración numérica de 2,
3 y N cuerpos (asteroides, cometas y planetas) con clones sacados de la covarianza del JPL, encuentros cercanos y
resonancias. Es una herramienta teórica: integra y analiza; las efemérides de la noche, los eclipses y las
ocultaciones van en **Ephemerides**.

Es parte de la suite [Sculptor Observatorium](https://github.com/sculptor-astro-soft/observatorium) de Sculptor Astro
Soft, que reúne los programas de escritorio. Es la versión de escritorio de **Orbit Lab** (`nbody-android`). Está
pensada para aficionados, para estudiantes de liceo y de los primeros años de facultad, y para investigar en dinámica
de cometas. Está escrita en C con GTK2 y Cairo.

**Página oficial:** [sculptor-astro.net/escritorio/mechanica.html](https://sculptor-astro.net/escritorio/mechanica.html)

![Mechanica 0.1 en desarrollo: las resonancias de 153 Hilda con Júpiter](docs/captura.png)

![El sistema rotante del problema de 3 cuerpos: el troyano 22010 Kuzmina alrededor de L4](docs/captura-rotante.png)

## Qué hace (versión 0.1, en desarrollo)

- **Motor** (`core/`, sin GTK, portado de Orbit Lab y probado con `make test`):
  - **IAS15** (Rein & Spiegel 2015), de orden 15 y paso adaptativo, hacia adelante y hacia atrás.
  - **Los planetas** se integran juntos y guardan cada paso como polinomio («salida densa»). Sus estados de
    partida salen de VSOP87A y ELP/MPP02, sin red, o de **Horizons** (DE440), con red.
  - **Cada objeto y cada clon** es una partícula sin masa con su propio IAS15 que lee esa salida densa. Las
    partículas se reparten en hilos, y los planetas integran el tramo siguiente mientras ellas avanzan; el
    resultado no depende de cuántos hilos se usen.
  - **Fuerzas:** el término post-newtoniano del Sol y las fuerzas no gravitacionales de Marsden–Sekanina–Yeomans
    (A1, A2, A3; Yarkovsky como A2).
  - **Eventos:** encuentros a menos de 3 radios de Hill, con el mínimo refinado; choques con los planetas y el
    Sol; eyección más allá de 1000 ua (los dos límites se cambian en «Parámetros de integración»).
  - **Problemas:** **2 cuerpos** (el Sol y el objeto: se integra un período con 1000 pasos, sin clones ni
    fuerzas no gravitacionales), **3 cuerpos** (el Sol y un planeta, en órbita circular o real) y **N cuerpos** (los
    perturbadores elegidos; la Tierra y la Luna juntas o por separado).
- **Del JPL:** la órbita de cualquier asteroide o cometa del Small-Body Database, con su **covarianza** y sus
  parámetros no gravitacionales. Se baja con `curl` o `wget`.
- **Clones:** hasta 100 por objeto, al azar dentro de la elipse de incertidumbre (la normal multivariada de la
  covarianza, con semilla fija).
- **Época común:** las órbitas que vienen en otra época se llevan al comienzo de la integración integrándolas con los
  planetas, antes de empezar.
- **Varios objetos por integración**, cada uno con sus clones.
- **El paso:** viene cargado con el máximo admitido, 1/20 del período orbital más corto entre los planetas que se
  integran y los objetos (1/1000 del período en 2 cuerpos, que es una sola vuelta y se guarda en cada paso).
  - Se puede bajar para más precisión, nunca subir.
  - Con IAS15 es el paso máximo: el integrador lo achica solo donde hace falta.
- **Qué se guarda y cada cuánto:** el intervalo de guardado es independiente del paso, pero nunca más fino que él;
  viene con diez pasos (sin pasar de 5000 muestras). Las columnas siguen el orden de `element.out` de Mercury:
  - elementos asteroidales (a e i ω Ω M), cometarios (q e i ω Ω T) o todos (a q e i ω Ω M T, sin repetir);
  - posición y velocidad heliocéntricas;
  - la q más baja y la e más alta de cada intervalo;
  - T_J.

  Además se puede guardar la energía del sistema con su error y los elementos de los planetas. El formato es CSV
  o binario de 64 o 32 bits. **Antes de correr se calcula el espacio en disco.**
- **Ventana:**
  - La integración nueva se arma a la derecha, con un nombre (o «Integración N»). Para agregar objetos se escribe el
    número, el nombre o la designación y se baja del JPL; o se elige uno del **catálogo del MPC** que viene con el
    programa (unos 27 000 objetos por familia, en la pestaña Objetos), sin red ni covarianza.
  - En 3 cuerpos el planeta se elige en «Perturbadores»; en N cuerpos, todos los planetas.
  - El integrador se elige en una lista (para qué sirve cada uno está en Ayuda → Referencias); abajo a la
    izquierda, la actividad del procesador en el último minuto.
  - Integrar abre un **proceso aparte** con prioridad baja (`nice`). La ventana muestra el avance, con pausa y
    detener, y se puede cerrar sin cortar la integración.
  - La pestaña **Integraciones** tiene una ficha por integración (nombre, problema, años, MB y estado), agrupada por
    objeto, familia o fecha. Con el clic derecho se abre su carpeta o se **borra** (con confirmación).
- **Resultados** (portados de Orbit Lab), con las pestañas que corresponden a cada problema:
  - **Resumen:** lo que pasó con cada objeto y sus clones, los encuentros, el error de energía y el espacio usado.
  - **Gráficas:** los elementos contra el tiempo, apilados; los clones finos, el nominal grueso. Se arrastran, la
    rueda hace zoom. En 2 cuerpos, además la energía y el momento angular; en 3, C_J y T_P; en N, T_J.
  - **Órbitas:** las órbitas y los planetas animados en tiempo continuo (entre muestras, por el movimiento
    kepleriano), con la velocidad a elección; se **giran arrastrando** en tiempo real; en 2 cuerpos la vuelta se
    repite. Si un objeto choca o es eyectado, queda marcado dónde y cuándo.
  - **Rotante** (3 cuerpos): el camino en el sistema que gira con el planeta, los puntos de Lagrange y las **curvas
    de velocidad cero** de la constante de Jacobi.
  - **Resonancias** (N cuerpos): el ángulo crítico de cada fracción cercana a P/P′ y los episodios de libración, y
    por dónde se mueve el objeto en a–e, a–i, e–i y N–a sobre el fondo de los asteroides conocidos.
  - **Encuentros** (3 y N cuerpos): la lista, con la energía y T_J antes y después, y la hipérbola alrededor del
    planeta a escala.
- **Ayuda → Referencias y algoritmos:** cada algoritmo, fórmula y trabajo en que se apoya un cálculo, con su cita
  (se puede copiar todo). En «Parámetros de integración» cada integrador dice para qué sirve; Wisdom–Holman y el
  híbrido de Mercury ya se ven, y llegan en la 0.2.
- Presentación, ícono, barra de herramientas, pantalla completa (P o F11), F1 con las teclas y los cuatro idiomas
  de la familia (Preferencias → Idioma). Sin visión nocturna: Mechanica no es observacional.

En la 0.2 vienen los
**integradores simplécticos** para 10⁵–10⁶ años, escritos desde los artículos:
- Wisdom–Holman;
- un híbrido al estilo de EVORB (Fernández, Gallardo y Brunini 2002), con Bulirsch–Stoer en los encuentros;
- RMVS3 como en SWIFT (Levison y Duncan 1994);
- el cambio de Chambers (1999) de Mercury.

La hoja de ruta completa está en [`docs/DISENO.md`](docs/DISENO.md).

## Instalar

| Sistema | Cómo |
|---|---|
| **Windows** 7, 8, 8.1, 10 y 11 | el instalador, desde la [página oficial](https://sculptor-astro.net/escritorio/mechanica.html), o [compilando](#windows-7-8-81-10-y-11) |
| **GNU/Linux**: Slackware, Debian, Ubuntu, Fedora… | [con la suite](#con-la-suite) (`./install.sh mechanica`) o [compilando](#gnulinux) |
| **BSD**: FreeBSD (y GhostBSD), NetBSD | [con la suite](#con-la-suite) o [compilando con `gmake`](#bsd) |

### Windows 7, 8, 8.1, 10 y 11

Windows 7 en adelante (7, 8, 8.1, 10 y 11). Es de 32 bits y anda también en los de 64.

El instalador y la versión portable se obtienen desde la página oficial,
[sculptor-astro.net/escritorio/mechanica.html](https://sculptor-astro.net/escritorio/mechanica.html):

- **Instalador:** `mechanica-win7-setup.exe`. Instala en «Archivos de programa\Sculptor Observatorium\Mechanica», con
  el acceso en el menú Inicio (carpeta «Sculptor Observatorium») y, si se elige, en el escritorio. En español,
  inglés, francés o portugués.
- **Portable:** `mechanica-win7-i686.zip`. Se descomprime en cualquier carpeta y se abre `bin\mechanica.exe`; no
  instala nada.

Los dos traen todo lo que hace falta: GTK 2, las fuentes y `curl.exe` para bajar las órbitas del JPL (Windows 7 no
lo trae). La versión y el commit se ven en «Agregar o quitar programas». El instalador no está firmado: Windows avisa
que el editor es desconocido.

**Desinstalar:** desde «Agregar o quitar programas» («Aplicaciones» en Windows 10 y 11). Borra solo Mechanica y
después **pregunta si se borran también tus archivos de Mechanica** (`%LOCALAPPDATA%\mechanica`: integraciones,
preferencias y caché); por omisión se conservan. **Nunca toca lo que comparten todas las apps**
(`%LOCALAPPDATA%\sculptor-astro-soft`).

**Compilarlo:** el código para armar el programa y el instalador está en este repo. Se arma desde Linux, con MinGW-w64
y la pila de GTK 2 para Windows 7 de
[observatorium/windows](https://github.com/sculptor-astro-soft/observatorium/tree/main/windows):

```sh
sh windows/make-app.sh mechanica ../mechanica       # en observatorium: el zip (y antes, sh windows/build-deps.sh)
sh tools/windows-installer.sh ZIP                   # en mechanica: el instalador (Debian/Ubuntu: apt install nsis)
```

`make windows WINROOT=…` compila solo el programa y las pruebas (`build-win/`). La acción `windows` de GitHub hace todo
eso con cada cambio y corre las pruebas con Wine, para comprobar que la compilación para Windows no se rompe; no
publica el instalador.

Para instalar varias apps de una vez está el instalador de toda la suite (se eligen cuáles), también desde
[el sitio](https://sculptor-astro.net/escritorio/suite.html).

### Con la suite

Mechanica se puede instalar sola o junto con las demás apps con el instalador de
[Sculptor Observatorium](https://github.com/sculptor-astro-soft/observatorium):

```sh
git clone https://github.com/sculptor-astro-soft/observatorium.git
cd observatorium
./install.sh mechanica          # solo Mechanica; sin nombres, todas las apps
```

### Compilar desde el código

```sh
make            # el programa
make test       # las pruebas del núcleo, sin GTK
make asan       # las mismas con AddressSanitizer y UBSan
make install    # en /usr/local; PREFIX=/usr para /usr, DESTDIR para armar paquetes
```

Hace falta GTK 2.24 (con Cairo y Pango), gettext (`msgfmt`) y un compilador de C99.
`curl` (o `wget`) baja las órbitas del JPL; el catálogo del MPC viene con el programa, en `data/catalog/`.

**Si falta algo**, `make` lo avisa antes de compilar y dice qué paquete instalar. Para comprobarlo a mano:

```sh
pkg-config --modversion gtk+-2.0      # tiene que decir 2.24.x
msgfmt --version                      # viene con gettext
```

Las pruebas (`make test`) no necesitan GTK: alcanza con un compilador de C.

#### GNU/Linux

**Slackware 15.0** (también de 32 bits): en una instalación completa está todo.

**Debian y Ubuntu:** GTK 2 sigue en los repositorios (Debian 12 y 13, Ubuntu 22.04 y 24.04).

```sh
sudo apt install build-essential pkg-config libgtk2.0-dev gettext git curl
git clone https://github.com/sculptor-astro-soft/mechanica.git
cd mechanica
make
make test
sudo make install          # o ./mechanica sin instalar
```

**Fedora:** `sudo dnf install gcc make pkgconf-pkg-config gtk2-devel gettext git curl`

#### BSD

**FreeBSD** (y GhostBSD), con GNU make:

```sh
pkg install gtk2 pkgconf gettext-tools gmake git curl
git clone https://github.com/sculptor-astro-soft/mechanica.git
cd mechanica
gmake
gmake test
gmake install              # en /usr/local
```

**NetBSD**, con los paquetes de pkgsrc (`pkgin`) y GNU make. GTK y gettext quedan en `/usr/pkg`, y el
Makefile los busca ahí solo:

```sh
pkgin install gtk2+ pkg-config gettext-tools gmake git curl
git clone https://github.com/sculptor-astro-soft/mechanica.git
cd mechanica
gmake
gmake test
gmake install              # en /usr/local, como root (su, sudo o doas)
```

**OpenBSD y DragonFly:** lo mismo, con GTK 2 de sus paquetes (en OpenBSD, `pkg_add gtk+2 gettext-tools gmake git`) y
`gmake`.

### Desinstalar

```sh
./uninstall.sh                                   # desde el código fuente
/usr/local/share/mechanica/uninstall.sh      # sin el código: make install deja una copia
```

Borra **solo Mechanica**: el programa, sus datos, las traducciones, la entrada del menú, el ícono y la documentación.
Después **pregunta si se borran también tus archivos de Mechanica** (`~/.local/share/mechanica`, `~/.config/mechanica`,
`~/.cache/mechanica`); por omisión se conservan. Si hace falta, pide `sudo` (o `doas`) solo; los archivos que borra son los del
usuario que lo llamó.

**Nunca toca lo que comparten todas las apps** (`~/.config/sculptor-astro-soft`: el idioma y el perfil del
observador). Eso se ofrece borrar solo al desinstalar la suite entera, con `observatorium/uninstall.sh`.

Busca solo dónde está instalada (si no, en `/usr/local`); para otro lugar, `--prefix`. Sin preguntas: `--purge` borra
también tus archivos y `--keep-data` los conserva; `--dry-run` muestra lo que borraría. `make uninstall` borra solo
lo instalado.

## Uso

### Línea de comandos

```
mechanica --examples                          # los ejemplos para estudiantes
mechanica --new 1P 2P --years -2000 --clones 20 --every 30 --save com,xyz,ext
                                              # baja las órbitas del JPL, arma la integración y la integra
mechanica --new 3753 --problem 3 --planet earth --years 3000
                                              # problema restringido circular: el Sol, la Tierra y Cruithne
mechanica --new Kuzmina --catalog --problem 3 --years 600 --title "Un troyano"
                                              # del catálogo del MPC que viene con el programa, sin red
mechanica --new 99942 --clones 50 --moon --horizons --estimate
                                              # solo arma run.json y dice cuánto ocuparía
mechanica --run carpeta/run.json              # integra (o vuelve a integrar) una integración guardada
mechanica --elements 1.0 0.9 17 30 60 5       # estado heliocéntrico desde a e i Ω ω M (grados)
mechanica carpeta                             # abre la ventana con esa integración
```

`mechanica --help` muestra todas las opciones (`--step`, `--every`, `--save`, `--format`, `--planets`, `--real`,
`--lov`, `--threads`…). Ctrl+C detiene una integración y deja guardado lo integrado.

## Datos y archivos

```
~/.config/mechanica/desktop.ini         preferencias y lo último de «integración nueva»
~/.local/share/mechanica/runs/FECHA-NOMBRE/
    run.json        la integración completa (órbitas y covarianzas incluidas): se puede repetir con --run
    p0000.csv …     una por partícula (el objeto nominal y después sus clones), con las columnas elegidas
    encounters.csv  cada encuentro: cuerpo, fecha, distancia mínima, velocidad relativa, órbita antes y después
    energy.csv      energía del sistema y su error relativo en cada muestra
    planets.csv     elementos y estado de los planetas (siempre desde la ventana; lo usan las vistas)
    summary.json    el destino de cada partícula, sus encuentros, el error de energía y las columnas
    status          el avance mientras corre (lo lee la ventana)
```

Los nombres de las columnas, las claves y los números de los archivos no se traducen. Los binarios son filas de
`float64` (o el tiempo en `float64` y el resto en `float32`), con las columnas que dice `summary.json`.

En Windows todo eso va en `%LOCALAPPDATA%\mechanica\` (`desktop.ini` y `runs\`).

El idioma se elige una vez para todas las apps de la suite y se guarda en `~/.config/sculptor-astro-soft/`
(en Windows, `%LOCALAPPDATA%\sculptor-astro-soft\`).

## Créditos

- Motor portado de Orbit Lab (`nbody-android`, Sculptor Astro Soft), escrito desde los artículos: IAS15 (Rein &
  Spiegel 2015, MNRAS 446, 1424), fuerzas no gravitacionales (Marsden, Sekanina y Yeomans 1973). Masas de DE440
  (Park et al. 2021, AJ 161, 105). VSOP87A (Bretagnon y Francou 1988) y ELP/MPP02 (Chapront y Francou 2003),
  truncadas para 1900–2100, en `data/ephem/`.
- Catálogo de `data/catalog/` (el mismo de Orbit Lab, de sus `tools/catalog.py` y `tools/belt.py`): una selección
  por familias de MPCORB.DAT y CometEls.txt del Minor Planet Center, y los mapas de densidad del cinturón hechos
  con todo el catálogo del MPC y los elementos propios de AstDyS (familias según Nesvorný et al. 2015).
- Fuentes de la presentación: Marcellus SC y EB Garamond (SIL Open Font License, ver `data/fonts`).
- Módulos comunes de la familia (iguales en todas las apps): `src/splash.*` y `src/splash_img.h` (el medallón de
  `art/splash/`, compilado con `tools/png2c.py`), `src/i18n.*` y `core/gettext.h`, `src/app_icon.*` y
  `src/app_icon_img.h` (el ícono: el dibujo del medallón sin el anillo, `art/icon/`), `src/sculptor_icons.*` (la barra).
- El medallón es el problema restringido de tres cuerpos en el sistema rotante: curvas de velocidad cero, los cinco
  puntos de Lagrange y una órbita de renacuajo integrada alrededor de L4 (`tools/splash_art_mechanica.py`).

## Autor

**MSc. Santiago Roland**, astrónomo, [Sculptor Astro Soft](https://sculptor-astro.net).

Para el desarrollo de esta aplicación se utilizó la asistencia de herramientas de inteligencia artificial.

## Licencia

GNU General Public License, versión 3 o posterior (ver [`LICENSE`](LICENSE)). © 2026 Santiago Roland, Sculptor Astro Soft.

Los algoritmos están escritos desde los artículos (Ayuda → Referencias); REBOUND, SWIFT y Mercury se usan solo
para comparar resultados.
