/* Mechanica — una solución orbital como la da el Small-Body Database del JPL, sus clones desde la covarianza y la
 * lectura de las respuestas del SBDB y de Horizons. Portado de Orbit Lab (engine/Clones.kt, app/Jpl.kt).
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_ORBIT_H
#define MC_ORBIT_H

#include "consts.h"
#include "forces.h"

#define MC_COV_MAX 9

/* Elementos cometarios en una época (TDB), heliocéntricos, eclíptica y equinoccio J2000, con los parámetros no
 * gravitacionales y, si está publicada, la covarianza. Ángulos en grados como en la base; tp: paso por el
 * perihelio (JD TDB). */
typedef struct {
    double epoch, e, q, tp, node, peri, i;
    int has_ng;
    McNonGrav ng;
    int ncov;                            /* 0 = sin covarianza; si no 6 a 9 */
    char cov_labels[MC_COV_MAX][8];      /* e q tp node peri i y quizá A1 A2 A3 */
    double cov[MC_COV_MAX][MC_COV_MAX];
} McOrbit;

/* Lo que se sabe del objeto además de la órbita. */
typedef struct {
    char name[128], des[64], kind[8], orbit_class[64], notes[256];
    int neo, pha, comet;
    double radius_km;
    McOrbit orbit;
} McSbdbObject;

void mc_orbit_helio_state(const McOrbit *o, double s[6]);
double mc_orbit_value(const McOrbit *o, const char *label);
void mc_orbit_set(McOrbit *o, const char *label, double v);

typedef enum { MC_CLONES_RANDOM, MC_CLONES_LOV } McCloneMode;

/* n clones de o: RANDOM los saca de la normal multivariada (factor de Cholesky de la covarianza, semilla fija para
 * poder repetir una corrida); LOV los reparte parejos de −sigma a +sigma a lo largo de la dirección de mayor
 * incertidumbre (la línea de variaciones). Devuelve cuántos escribió en out (0 sin covarianza). */
int mc_clones_make(const McOrbit *o, int n, McCloneMode mode, unsigned long long seed, double sigma, McOrbit *out);

/* Generador propio (xoshiro256**), para que los clones sean los mismos en cualquier máquina. */
typedef struct { unsigned long long s[4]; int has_spare; double spare; } McRng;
void mc_rng_seed(McRng *r, unsigned long long seed);
double mc_rng_uniform(McRng *r);      /* (0, 1) */
double mc_rng_gauss(McRng *r);

/* Lee la respuesta JSON de sbdb.api (con cov=mat&phys-par=1). 0 bien; −1 error con el mensaje en err; −2 si
 * coinciden varios objetos (sus nombres separados por «\n» en err). */
int mc_sbdb_parse(const char *json, McSbdbObject *out, char *err, int errlen);
/* Lee el primer vector (x y z vx vy vz) de una respuesta JSON de horizons.api con VEC_TABLE=2 y CSV. */
int mc_horizons_parse(const char *json, double s[6]);

/* El comando de Horizons de cada cuerpo: baricentros de los sistemas planetarios; la Tierra y la Luna aparte. */
const char *mc_horizons_command(McBodyId b);

/* Las URL de las consultas (el texto de q se codifica). */
void mc_sbdb_url(const char *query, char *url, int len);
void mc_horizons_url(McBodyId b, double jd, char *url, int len);

/* Baja una URL con curl (o wget si no hay curl) a un texto nuevo (free). NULL si falla, con el motivo en err. */
char *mc_fetch(const char *url, char *err, int errlen);

#endif
