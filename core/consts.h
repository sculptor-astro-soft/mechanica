/* Mechanica — unidades y cuerpos del motor (core/, sin GTK).
 *
 * Unidades de todo el motor: unidad astronómica, día (TDB) y GM en au³/d². Las masas son las de DE440
 * (Park et al. 2021), dadas en km³/s² y convertidas acá. Portado de Orbit Lab (engine/Constants.kt).
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_CONSTS_H
#define MC_CONSTS_H

#define MC_AU_KM   149597870.7
#define MC_DAY_S   86400.0
#define MC_YEAR_D  365.25
#define MC_J2000   2451545.0
#define MC_PI      3.14159265358979323846
#define MC_TWO_PI  (2.0 * MC_PI)
#define MC_DEG     (MC_PI / 180.0)
/* Velocidad de la luz en au/d. */
#define MC_C       (299792.458 * MC_DAY_S / MC_AU_KM)

/* GM en km³/s² → au³/d². */
static inline double mc_gm(double km3s2)
{
    return km3s2 * MC_DAY_S * MC_DAY_S / (MC_AU_KM * MC_AU_KM * MC_AU_KM);
}

typedef enum {
    MC_SUN, MC_MERCURY, MC_VENUS,
    MC_EARTH,   /* la Tierra sola (cuando la Luna es un cuerpo aparte) */
    MC_MOON,
    MC_EMB,     /* la Tierra y la Luna juntas en su baricentro (corridas largas) */
    MC_MARS, MC_JUPITER, MC_SATURN, MC_URANUS, MC_NEPTUNE,
    MC_NBODIES
} McBodyId;

typedef struct {
    const char *key;     /* clave corta, la de los archivos: "jupiter" */
    double gm_km;        /* GM en km³/s² (DE440) */
    double radius_km;    /* radio ecuatorial, el de los choques */
    const char *name;    /* en español, para mostrar con _() */
} McBody;

/* La tabla está en bodies.c. */
extern const McBody MC_BODIES[MC_NBODIES];

#define MC_GM_SUN  mc_gm(132712440041.279419)

#endif
