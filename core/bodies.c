/* Mechanica — los cuerpos que pueden perturbar: GM de DE440 (Park et al. 2021) y radio ecuatorial.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "consts.h"
#include "gettext.h"

const McBody MC_BODIES[MC_NBODIES] = {
    [MC_SUN]     = { "sun",     132712440041.279419, 695700.0, N_("Sol") },
    [MC_MERCURY] = { "mercury", 22031.868551,        2439.7,   N_("Mercurio") },
    [MC_VENUS]   = { "venus",   324858.592000,       6051.8,   N_("Venus") },
    [MC_EARTH]   = { "earth",   398600.435507,       6378.137, N_("Tierra") },
    [MC_MOON]    = { "moon",    4902.800118,         1737.4,   N_("Luna") },
    [MC_EMB]     = { "emb",     403503.235502,       6378.137, N_("Tierra–Luna") },
    [MC_MARS]    = { "mars",    42828.375816,        3396.2,   N_("Marte") },
    [MC_JUPITER] = { "jupiter", 126712764.100000,    71492.0,  N_("Júpiter") },
    [MC_SATURN]  = { "saturn",  37940584.841800,     60268.0,  N_("Saturno") },
    [MC_URANUS]  = { "uranus",  5794556.400000,      25559.0,  N_("Urano") },
    [MC_NEPTUNE] = { "neptune", 6836527.100580,      24764.0,  N_("Neptuno") },
};
