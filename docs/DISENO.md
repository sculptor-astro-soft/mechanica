# Mechanica — diseño (2-dic-2026)

App de escritorio de Sculptor Astro Soft de **integración numérica de 2, 3 y N cuerpos**: asteroides, cometas y planetas, con clones, encuentros cercanos y resonancias. Es la versión de escritorio de **Orbit Lab** (`sculptor-astro-soft/nbody-android`, v0.2), portada a C + GTK2 con el diseño de la familia de escritorio.

Es una **herramienta teórica**: solo integra y analiza. Las efemérides de la noche, los eclipses y las ocultaciones van en **Ephemerides**, que es otra app.

Repo: `sculptor-astro-soft/mechanica` (público). Descripción:
> Numerical integration of 2, 3 and N bodies: asteroids, comets and planets, with clones, close encounters and resonances. C + GTK2

---

## 0. Decisiones (2-dic-2026)

- **Medallón**: el problema restringido de tres cuerpos en el sistema rotante, con las curvas de velocidad cero,
  los cinco puntos de Lagrange y una órbita de renacuajo integrada alrededor de L4 (μ = 0.012). Se dibuja con
  `tools/splash_art_mechanica.py`, que usa el aro y las funciones de `uranographia/tools/splash_art.py`; quedan
  también las variantes del ocho de Chenciner–Montgomery y del cometa con clones.
- **Lema**: «Orbits, integrated over the ages».
- **Licencia** (decidida el 2-dic): **GPL v3 o posterior**, como la familia. Los integradores y algoritmos se
  escriben desde los artículos (Rein & Spiegel 2015, Wisdom & Holman 1991, Levison & Duncan 1994, Chambers 1999, …),
  citándolos en Ayuda → Referencias; SWIFT y Mercury no tienen una licencia libre clara y sirven solo para
  comparar resultados. REBOUND es GPL v3, compatible.
- **Integradores** (2-dic-2026): además de portar IAS15, la 0.2 trae los simplécticos para 10⁵–10⁶ años, escritos
  desde los artículos: Wisdom–Holman, un híbrido al estilo de **EVORB** (Fernández, Gallardo y Brunini 2002: segundo
  orden y Bulirsch–Stoer en los encuentros; se compara con ORBE), RMVS3 de SWIFT y el cambio de Chambers (Mercury).
- **El paso** (corregido el 2-dic): viene **precargado con el máximo admitido**, 1/20 del período más corto entre
  los planetas integrados y los objetos (puede variar con el integrador); el usuario lo baja para más precisión,
  nunca lo sube. En IAS15 es el paso máximo. La salida viene con **diez pasos** (sin pasar de 5000 muestras), se
  cambia, y nunca es más fina que el paso.
- **Salida configurable**: elementos **asteroidales, cometarios o todos**, en el orden de `element.out` de
  Mercury (a q e i ω Ω M T, sin repetir e, i, ω, Ω); posición y velocidad heliocéntricas, q mínima y e máxima por
  intervalo, T_J; energía del sistema; elementos de los planetas (siempre, salvo que se pida lo contrario: los usan
  las vistas). CSV o binario (64 o 32 bits). El espacio en disco se calcula antes de correr.
- **Problemas**: 2 cuerpos (el Sol y el objeto: **un período**, no un tiempo dado, y la animación lo repite; sin
  clones ni fuerzas no gravitacionales), 3 cuerpos (el Sol y un planeta a elección, en órbita **circular o real**;
  el planeta se elige en «Perturbadores») y N cuerpos (los perturbadores elegidos).
- **Sin visión nocturna** (2-dic): Mechanica no es observacional. Es la única excepción a la regla de la familia.
- **Integraciones con nombre** (2-dic): el que se escribe, o «Integración N». La ficha dice el problema, los años, los MB
  y el estado; clic derecho para abrir la carpeta o borrarla (con confirmación de que se borran todos sus archivos).
- **Panel de la integración nueva** (2-dic): «Parámetros de integración» con «Tiempo de integración [ ] años», el
  integrador en una lista (solo el nombre; para qué sirve cada uno, en Ayuda → Referencias), el paso, los
  encuentros en radios de Hill (3) y la eyección en ua (1000), y los hilos. «Guardar» compacto en dos columnas; los
  elementos de los planetas se guardan siempre. El gráfico del procesador va abajo a la izquierda. Los clones son
  siempre la normal multivariada en la elipse de incertidumbre (se sacó la opción LOV); «con covarianza» se dice
  «con elipse de incertidumbre». En toda la interfaz, «integración» en vez de «corrida».
- **2 cuerpos** (2-dic): paso de 1/1000 del período y una muestra por paso. **Órbitas** se anima en tiempo continuo
  (cada muestra llevada por Kepler hasta el instante), con velocidad a elección.
- **Hilos** (2-dic): los planetas integran el tramo siguiente mientras las partículas avanzan en los hilos sobre una
  copia del tramo actual (mismo resultado; con un objeto, el tiempo baja de 51 a 34 s en la prueba de 3000 años).
- **Vistas** (2-dic): todas portadas de Orbit Lab, «tal cual»: Gráficas apiladas, Órbitas animadas que se giran
  arrastrando (en todos los problemas), Rotante con los puntos de Lagrange y las curvas de velocidad cero (3
  cuerpos), Resonancias con el ángulo crítico y los planos de elementos sobre el cinturón (N cuerpos) y Encuentros
  (3 y N cuerpos). Se muestran solo las pestañas que corresponden al problema.
- **Integraciones**: varios objetos por integración, cada uno con sus clones; las órbitas se bajan del SBDB con su
  covarianza y se llevan a la época común integrándolas antes de empezar. Familias enteras, más adelante.
- **Tomado sin confirmar** (se puede cambiar): el sistema rotante es una pestaña de las integraciones de 3 cuerpos (no
  un modo aparte), el catálogo del MPC va empaquetado (`data/catalog/`, el de Orbit Lab; también con `--catalog`)
  y el techo de clones es 100.


## 1. Lo común a la familia de escritorio (decidido)

El detalle está en el doc del proyecto **`claude/familia-escritorio-diseno.md`**. Lo esencial:

- **C (gnu99) + GTK 2.24 + Cairo + Pango**, libm. Sin GTK3. Para la red se usan **curl o wget externos** (`g_spawn_async`).
- Tiene que correr en **Slackware 15.0** (también 32 bits) con **4 GB de RAM**, y también en Debian/Ubuntu. También compila en **FreeBSD** (y GhostBSD) con `gmake`: `tools/sas-bsd.mk` (copia de `observatorium/bsd/sas-bsd.mk`, igual en todas) agrega `LOCALBASE` para gettext; el gráfico del procesador lee `kern.cp_times` en lugar de `/proc/stat`. NetBSD y OpenBSD, a futuro. **Windows 7 en adelante:** la acción `windows` (`.github/workflows/windows.yml`) arma con cada push el zip (`observatorium/windows/make-app.sh`) y el instalador NSIS (`tools/windows-installer.{sh,nsi}`); desde el 1-ene-2027 solo compila y prueba (Wine), sin publicar ni dejar artefactos: los instaladores se compilan y se guardan en el repo privado `sculptor-astro-soft/windows-builds` y se venden desde el sitio. El Makefile y el script NSIS quedan en el repo como parte del código fuente (GPL).
  - Compilar con `-D_FILE_OFFSET_BITS=64`.
  - `make install` sin `install -D`.
  - La carpeta de datos también se busca por `/proc/curproc/exe`.
- **README** con la sección «Debian y Ubuntu»:
  - `sudo apt install build-essential pkg-config libgtk2.0-dev gettext curl git`, más la línea de Fedora.
  - El Makefile avisa antes de compilar si faltan GTK 2 o `msgfmt`.
- **Ventana sobria, GTK2 clásico tipo Sylpheed:**
  - Izquierda: pestañas con **fichas con miniatura**. Centro: la vista. Derecha: controles. Abajo: información y barra de estado.
  - Visión nocturna, F11 pantalla completa y F1 con la lista de teclas. **Mechanica no tiene visión nocturna** (no es observacional).
  - Tema opcional «Clásico Unix (Motif / NeXT)».
- **Barra de herramientas** común:
  - Íconos propios en Cairo en una grilla de 24×24, con el tamaño `sculptor-toolbar` de 20×20.
  - Solo íconos, con el nombre y la tecla en el tooltip; en visión nocturna, solo texto.
  - Los botones no toman el foco.
  - Módulo `sculptor_icons.{c,h}`.
- **Módulos comunes idénticos en todas las apps** (copiarlos de Selenographia, que es la más reciente). Si se cambia uno, se cambia en todas:
  - `splash.{c,h}`: presentación de 600×256 con medallón, título en Marcellus SC, lema en inglés en EB Garamond itálica y versión. Las fuentes van en `data/fonts/`, y el medallón se compila con `tools/png2c.py`.
  - `i18n.{c,h}` + `core/gettext.h`:
    - Español en el código con `_()`, `N_()` y `C_()`, más `ngettext`; `po/en.po`, `fr.po` y `pt.po`.
    - Idioma del sistema, o el elegido en Preferencias para todas las apps (`~/.config/sculptor-astro-soft/idioma`).
    - Llamar `i18n_init(LOCALEDIR)` antes de `gtk_init`. `LC_NUMERIC` siempre "C".
  - `app_icon.{c,h}`: el ícono de ventana, el dibujo del medallón sin el anillo (`make icon`). `make install` lo instala en hicolor como `mechanica`.
  - `sculptor_icons.{c,h}`: la barra.
- **Lo que va a archivos no se traduce:** CSV, JSON, cabeceras y registros.
- **Forma de trabajo:** cada cambio en una **rama con su PR**, y se fusiona a `main` **solo cuando el usuario lo dice**.
- **Público:** aficionados y estudiantes de liceo y primeros años de facultad. Esta app además tiene que servirle al usuario para investigación en cometas: su tesis de maestría fue sobre el posible origen común de cometas con elementos parecidos, con Mercury, criterios D de Southworth–Hawkins, Drummond y Jopek, clones desde las covarianzas del JPL y la fragmentación de 169P/NEAT.

**Licencia:** GPL v3 o posterior (decidido el 2-dic-2026).

---

## 2. Qué trae Orbit Lab (lo que hay que portar)

El código está en `nbody-android`: `engine/` es Kotlin puro (unas 1.900 líneas) y `app/` es la interfaz Compose.

### Motor (`engine/`) → `core/` en C, sin GTK, con `make test`

- **`Ias15.kt`:** IAS15 (Rein & Spiegel 2015).
  - Gauss–Radau de orden 15, predictor–corrector, paso adaptativo.
  - Tiempo como suma compensada de dos partes.
  - **Paso (16-dic-2026):** criterio de Pham, Rein & Spiegel (2024), el de REBOUND desde 2024: τ² = 2|a|²/(|j|² + |a||s|)
    por cuerpo, paso = (5040 ε)^(1/7) τ. El original (|b₇|/|a|) amplificaba el redondeo en los encuentros cercanos y el
    paso se hundía al mínimo: un clon de Apophis en 2029 hacía 195 000 pasos de 1e-7 días. Orbit Lab (`Ias15.kt`)
    tiene el mismo criterio viejo.
- **`Planets.kt`:**
  - Sol y Mercurio a Neptuno como baricentros. La Tierra como baricentro Tierra–Luna, o la Tierra y la Luna por separado.
  - Masas DE440. Mercurio o Venus, si se dejan afuera, se suman al Sol.
  - Estado inicial desde **Horizons** (con red) o desde **VSOP87A / ELP-MPP02** (sin red: `Vsop.kt`, `Elp.kt`).
  - Cada paso planetario guarda su polinomio: es la *salida densa* que leen las partículas.
- **`Particle.kt`:**
  - Cada objeto y cada clon tiene su propio IAS15 que lee los planetas de esa salida densa, repartidos en hilos.
    Cada hilo toma la próxima partícula libre (no una lista fija), porque un clon en un encuentro cuesta mucho más.
  - **El resultado no depende de la cantidad de hilos.**
- **`Forces.kt`:**
  - 1PN del Sol (siempre).
  - Fuerzas no gravitacionales de Marsden–Sekanina–Yeomans (A1, A2, A3; Yarkovsky como A2 con g = 1/r²), durante una cantidad de años que se elige.
- **`Kepler.kt`:** elementos ↔ estado, para elipses e hipérbolas.
- **`Clones.kt`:**
  - Hasta 30 clones por objeto, de la normal multivariada de la covarianza, con semilla fija.
  - El usuario pensaba llevarlo a 50–100 clones sin masa.
- **`Run.kt`:**
  - Encuentros a menos de k radios de Hill, con el mínimo refinado por sección áurea sobre el polinomio del paso.
  - Choques con el radio físico o con el Sol, y eyección más allá de r_max.
  - Muestras en una grilla fija, con la q más baja y la e más alta de cada intervalo.
  - Unas ocho muestras por órbita, entre 500 y 4000.
- **`Resonance.kt`:** ángulo crítico σ = u λ − w λ′ − (u − w) ϖ, y detección de libración con su centro y su amplitud.
- **`Archive.kt`:** escribe y lee la integración.
- **Pruebas a portar** (`engine/src/test`):
  - Elementos ↔ estado.
  - IAS15 en una órbita de e = 0.9 durante 20 períodos (|Δa| < 1e-11), y la vuelta al inicio.
  - Energía de los planetas en 100 años (< 1e-12).
  - Marte como partícula sin masa contra VSOP87.
  - Que los clones reproduzcan σ y la correlación de la covarianza.
  - Una libración 3:2 sintética.
  - Una integración escrita y leída.

### Lo que viene de `app/` (interfaz y datos)

- **`Jpl.kt`:** cualquier asteroide o cometa del **SBDB** (órbita, covarianza, parámetros no gravitacionales, tamaño).
- **`Catalog.kt` + `tools/catalog.py`:** catálogo del MPC por familias, rehecho cada mes por la CI de Android:
  - Asteroides: NEO, Hungarias, cinturón principal brillante, Hildas, troyanos, centauros y TNO.
  - Cometas: familia de Júpiter, tipo Encke, tipo Halley, largo período e hiperbólicos.
  - En escritorio se puede bajar a demanda o empaquetar el mismo CSV.
- **`Presets.kt`:** ejemplos para estudiantes. Apophis (2029), 2024 YR4 (2032), Bennu, 1P/Halley, 2P/Encke, 67P, Cruithne (herradura), Kamoʻoalewa (cuasisatélite), Phaethon, Hilda (3:2 con Júpiter), Plutón (3:2 con Neptuno) y ʻOumuamua (hiperbólico).
- **`CustomOrbit.kt`:**
  - Órbita escrita a mano: época, a o q, e, i, Ω, ω, M o T, y σ opcionales.
  - Tisserand respecto de Júpiter en la ficha.
- **`R3.kt` + `RotatingView.kt`:** el **problema restringido de 3 cuerpos** en el sistema rotante, para enseñar.
- **Estimación antes de correr:**
  - Tiempo y tamaño medidos en la propia máquina, con sugerencias: sumar Mercurio al Sol, usar el baricentro Tierra–Luna, menos clones o menos años.
  - En el teléfono además frenaba si se calentaba. En escritorio alcanza con `nice` y elegir la cantidad de hilos.
- **Resultados en cinco pestañas:**
  - **Resumen.**
  - **Gráficas** apiladas 4:1 contra el tiempo: a, e, i, ω, M y Ω para asteroides; q, e, i, ω, Ω y T para cometas; y T_J. Los clones en línea fina y el nominal grueso.
  - **Órbitas:** visor con deslizador de tiempo, animación, rotación y vector al perihelio.
  - **Resonancias:** σ contra el tiempo, y los planos a–e, a–i y a–q con las ubicaciones de las resonancias.
  - **Encuentros:** cada uno con las dos órbitas en ese momento y el camino de dos cuerpos alrededor del planeta, a escala.
- **Lo que el usuario pidió al probar la 0.1 de Android** (sigue valiendo):
  - Sin opción de relatividad (va siempre).
  - Clones con interruptor y deslizador.
  - Perturbadores como interruptores.
  - Los parámetros de encuentro y eyección, ocultos.
  - Línea gruesa = el objeto nominal, no el promedio.
- **Lo que seguía en Android:**
  - Un integrador **simbléctico híbrido**: Wisdom–Holman con encuentros RMVS3 como SWIFT, más el cambio de Mercury. Es para integraciones de 10⁵–10⁶ años: el usuario no quiere pasar del millón de años.
  - Posiciones **DE440** dentro de 1550–2650.
  - El **plano b**.

---

## 3. Propuesta para escritorio

### Ventana
- **Izquierda, pestaña «Integraciones»:**
  - Una **ficha por integración**, con miniatura: la órbita, o la gráfica de a y e en el tiempo.
  - Se agrupan por objeto, familia o fecha.
  - Un ícono de estado: en curso, terminada, con choque o con encuentro.
- **Otra pestaña, «Objetos»:** el catálogo por familias con búsqueda, los ejemplos y las órbitas propias.
- **Centro:** las vistas de resultados como pestañas: Resumen, Gráficas, Órbitas, Rotante (3 cuerpos), Resonancias (N cuerpos) y Encuentros (3 y N cuerpos), teclas 1–6. Solo se ven las del problema de la integración elegida.
- **Derecha:** la **integración nueva**. Lleva:
  - El objeto y sus clones.
  - Los perturbadores como casillas.
  - El intervalo hacia adelante o hacia atrás y el integrador.
  - Las fuerzas no gravitacionales.
  - Los hilos y la estimación de tiempo y tamaño.
- **Abajo:** el avance (año alcanzado, tiempo restante, encuentros, choques y eyecciones hasta el momento), con pausa y detener.

### Arquitectura
- **`core/` sin GTK:** el motor portado, más JSON y CSV. Es el mismo estilo de `core/` que comparten Photometria, Astrometria y Heliographia.
- **Las integraciones corren en un proceso aparte**, `mechanica --run integración.json`:
  - La ventana sigue respondiendo y se puede cerrar sin cortar una integración larga.
  - Lo mismo sirve como **línea de comandos** para lotes y para correr en un servidor sin pantalla.
  - La ventana lee el avance de un archivo de estado.
  - Los hilos van con `pthread`, y el resultado no depende de cuántos se usen.
- **Datos** en `~/.local/share/mechanica/`: una carpeta por integración con el JSON de entrada, las muestras en binario compacto o CSV, y el resumen.
  - Hay que **guardar poco**: el usuario no quiere archivos de cientos de MB.
- **Red:** SBDB y Horizons del JPL, y el catálogo del MPC, con curl externo.
- **Exportar:** CSV de los elementos, PNG de las gráficas, y los **dos PDF** de la familia. Uno para imprimir (blanco, poca tinta) y una infografía (azul noche y dorado). Se hacen con la superficie PDF de Cairo.

### Relación con las otras apps
- **Desde Astrometria:** la órbita que Astrometria determina (Väisälä o Gauss) se abre en Mechanica para integrarla hacia adelante o hacia atrás. Hay que acordar un formato de órbita común, que puede ser el JSON del SBDB.
- **Hacia Ephemerides:** Mechanica no hace efemérides de observación. Ephemerides puede pedirle una posición integrada, más adelante.

### Ideas para la investigación del usuario (más adelante; preguntar)
- **Criterios D** (Southworth–Hawkins, Drummond, Jopek) entre órbitas, y su evolución en el tiempo para objetos y clones: buscar el origen común de pares o familias de cometas.
- **Fragmentación:** clones con un Δv de separación en una fecha, como en los escenarios de 169P/NEAT.
- **Catálogo propio tipo AstDyS** de elementos propios o medios.

### Presentación
- **Medallón y lema:** decididos, ver la sección 0. La propuesta original (una órbita de cometa que se abre en un
  abanico de clones) quedó como variante en `tools/splash_art_mechanica.py`.

---

## 4. Hoja de ruta tentativa

- **0.1:**
  - Motor IAS15 + planetas (VSOP87A/ELP sin red, Horizons con red) + clones + eventos. **Hecho.**
  - SBDB con covarianza, varios objetos, época común, 2/3/N cuerpos, salida configurable con el espacio estimado,
    el paso recomendado. **Hecho.**
  - Las pruebas de Orbit Lab pasando en `make test`.
  - Línea de comandos `--run`.
  - Ventana con fichas (con nombre, borrar con clic derecho), objeto del SBDB, de los ejemplos o del catálogo del MPC
    empaquetado, y las vistas de Orbit Lab: gráficas apiladas, órbitas animadas, sistema rotante con curvas de
    velocidad cero, resonancias y encuentros. **Hecho** en la rama `vistas-0.1`.
  - Presentación, ícono, idiomas y barra de la familia desde el primer commit.
- **0.2:** órbitas a mano, los dos PDF, miniaturas en las fichas, exportar PNG y CSV de las vistas.
- **0.2 (integradores):** Wisdom–Holman, híbrido tipo EVORB, RMVS3 y el cambio de Mercury, para 10⁵–10⁶ años
  (adelantado desde la 0.4).
- **0.3:** la estimación previa del tiempo (el sistema rotante se adelantó a la 0.1).
- **0.5:** DE440 en 1550–2650, plano b, importar órbitas de Astrometria.
- **Después:** familias enteras en una integración, criterios D, fragmentación y catálogo de elementos.

## 5. Pendiente de decidir
- Si el catálogo del MPC empaquetado (`data/catalog/`, el de Orbit Lab) se puede además bajar para actualizarlo.
- El techo de clones en escritorio: ¿100?
