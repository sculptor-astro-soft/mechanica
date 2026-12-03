/* Mechanica — ejemplos para estudiantes. Ver presets.h.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "presets.h"
#include "consts.h"
#include "gettext.h"

#include <math.h>

#define B(x) (1u << (x))
#define ALL (B(MC_MERCURY) | B(MC_VENUS) | B(MC_EARTH) | B(MC_MARS) | B(MC_JUPITER) | B(MC_SATURN) | \
             B(MC_URANUS) | B(MC_NEPTUNE))
#define NO_MERCURY (ALL & ~B(MC_MERCURY))
#define OUTER (B(MC_JUPITER) | B(MC_SATURN) | B(MC_URANUS) | B(MC_NEPTUNE))

const McPreset MC_PRESETS[] = {
    { "99942", "Apophis",
      N_("El paso del 13 de abril de 2029, a un décimo de la distancia de la Luna: mirá cómo saltan a, e y el "
         "período; la Luna como cuerpo aparte."), 40, ALL, 1, 20, NAN },
    { "2024 YR4", "2024 YR4",
      N_("El «destructor de ciudades» de 2025: la Tierra quedó descartada en 2025 y la Luna en marzo de 2026 "
         "(JWST). Mirá el paso de 2032 con la órbita actual."), 12, ALL, 1, 30, NAN },
    { "101955", "Bennu",
      N_("El asteroide de OSIRIS-REx, con deriva Yarkovsky (A2) y acercamientos a la Tierra en los próximos "
         "siglos."), 200, ALL, 1, 20, NAN },
    { "1P", "1P/Halley",
      N_("Varias vueltas del Halley con sus fuerzas no gravitacionales; los clones se dispersan pronto (caos)."),
      2000, NO_MERCURY, 0, 10, 600 },
    { "2P", "2P/Encke",
      N_("El cometa de período más corto (3,3 años), origen de las Táuridas."), 2000, ALL, 0, 10, 600 },
    { "67P", "67P/Churyumov–Gerasimenko",
      N_("El cometa de Rosetta, de la familia de Júpiter: mirá los encuentros con Júpiter."),
      5000, NO_MERCURY, 0, 20, 300 },
    { "3753", "3753 Cruithne",
      N_("En órbita de herradura con la Tierra (resonancia 1:1)."), 3000, NO_MERCURY, 0, 5, NAN },
    { "469219", "469219 Kamoʻoalewa",
      N_("Un cuasisatélite de la Tierra, quizá un trozo de la Luna."), 1000, NO_MERCURY, 0, 5, NAN },
    { "3200", "3200 Phaethon",
      N_("Origen de las Gemínidas, perihelio a 0,14 ua."), 3000, ALL, 0, 10, NAN },
    { "153", "153 Hilda",
      N_("La resonancia 3:2 con Júpiter."), 20000, OUTER | B(MC_MARS), 0, 0, NAN },
    { "134340", N_("Plutón"),
      N_("La resonancia 3:2 con Neptuno (libración de unos 20 000 años)."), 100000, OUTER, 0, 0, NAN },
    { "1I", "1I/ʻOumuamua",
      N_("El primer visitante interestelar: órbita hiperbólica, saliendo del Sistema Solar."), 50, ALL, 0, 0, NAN },
};

const int MC_NPRESETS = (int)(sizeof MC_PRESETS / sizeof MC_PRESETS[0]);
