/* Mechanica — los planetas y la Luna sin red: VSOP87A (Bretagnon & Francou 1988) y ELP/MPP02 (Chapront & Francou
 * 2003), truncadas para 1900–2100 (data/ephem/). Heliocéntricas, eclíptica y equinoccio J2000, au.
 * Portado de Orbit Lab (engine/Vsop.kt, Elp.kt, Planets.kt: Ephem).
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_EPHEM_H
#define MC_EPHEM_H

#include "consts.h"

/* Carpeta de vsop87a.txt y elpmpp02.txt (data/ephem). Se leen la primera vez que hacen falta. */
void mc_ephem_set_dir(const char *dir);
/* 0 si están las dos series; si no, −1 y un mensaje en err. */
int mc_ephem_load(char *err, int errlen);

/* Posición heliocéntrica (au) del cuerpo en jd (TDB). MC_SUN da 0. */
void mc_ephem_helio_pos(McBodyId b, double jd, double out[3]);
/* Estado heliocéntrico (au, au/d): la velocidad por diferencias centrales de 4 puntos. */
void mc_ephem_helio_state(McBodyId b, double jd, double out[6]);
/* Posición geocéntrica de la Luna (km, eclíptica J2000) a t siglos julianos TDB desde J2000. */
void mc_elp_position(double t, double out[3]);

#endif
