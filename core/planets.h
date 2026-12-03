/* Mechanica — el Sol y los planetas integrados juntos (marco baricéntrico) con IAS15, guardando el polinomio de
 * cada paso para leer posiciones y velocidades en cualquier tiempo del tramo actual: la «salida densa» que leen
 * las partículas. Portado de Orbit Lab (engine/Planets.kt).
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_PLANETS_H
#define MC_PLANETS_H

#include "consts.h"
#include "ias15.h"

/* Qué cuerpos masivos se integran. El Sol siempre. La Tierra es el baricentro Tierra–Luna, o la Tierra y la Luna
 * por separado (moon). Mercurio y Venus, si se dejan afuera, suman su masa al Sol, salvo en los problemas «puros»
 * (2 cuerpos y 3 cuerpos), donde están exactamente los cuerpos pedidos. */
typedef struct {
    unsigned planets;   /* bits 1 << MC_MERCURY … 1 << MC_NEPTUNE (MC_EARTH = la Tierra o el baricentro) */
    int moon;
    int pure;
} McPerturbers;

#define MC_ALL_PLANETS ((1u << MC_MERCURY) | (1u << MC_VENUS) | (1u << MC_EARTH) | (1u << MC_MARS) | \
                        (1u << MC_JUPITER) | (1u << MC_SATURN) | (1u << MC_URANUS) | (1u << MC_NEPTUNE))

/* Los cuerpos en el orden de integración (el Sol primero) y su GM. Devuelve cuántos. */
int mc_perturbers_bodies(const McPerturbers *p, McBodyId *ids, double *gms);
double mc_perturbers_shortest_period(const McPerturbers *p);   /* días */

typedef struct McPlanetSystem McPlanetSystem;

/* jd0: comienzo (TDB); el tiempo propio cuenta días desde ahí. initial: estados heliocéntricos (au, au/d) por
 * cuerpo (MC_NBODIES × 6; NaN en [0] = sacarlo de VSOP87/ELP) o NULL. circular: cada planeta en una órbita
 * circular del radio de su semieje (el restringido circular con un solo planeta). gr: 1PN del Sol. */
McPlanetSystem *mc_planets_new(const McPerturbers *p, double jd0, int gr, double epsilon,
                               const double (*initial)[6], int circular);
void mc_planets_free(McPlanetSystem *s);

int mc_planets_n(const McPlanetSystem *s);
McBodyId mc_planets_body(const McPlanetSystem *s, int k);
const double *mc_planets_gm(const McPlanetSystem *s);
double mc_planets_jd0(const McPlanetSystem *s);
int mc_planets_index(const McPlanetSystem *s, McBodyId b);   /* −1 si no está */
double mc_planets_time(const McPlanetSystem *s);
double mc_planets_from(const McPlanetSystem *s);
double mc_planets_to(const McPlanetSystem *s);
long mc_planets_force_calls(const McPlanetSystem *s);
int mc_planets_steps_stored(const McPlanetSystem *s);

/* Una copia para leer: las partículas la leen mientras el sistema integra el tramo siguiente (en paralelo).
 * mc_planets_publish copia en ella el tramo actual del sistema. Se libera con mc_planets_free. */
McPlanetSystem *mc_planets_reader(const McPlanetSystem *s);
void mc_planets_publish(McPlanetSystem *reader, const McPlanetSystem *s);

/* Descarta los pasos guardados y empieza un tramo nuevo en el tiempo actual. */
void mc_planets_new_stretch(McPlanetSystem *s);
void mc_planets_set_max_step(McPlanetSystem *s, double days);
/* Integra guardando los pasos hasta t_end (cae justo) o hasta max_steps pasos. */
void mc_planets_advance(McPlanetSystem *s, double t_end, int max_steps);
/* Posiciones (y velocidades si vel no es NULL) baricéntricas de todos los cuerpos en t + off. Con sun_vel_only,
 * de las velocidades solo la del Sol (lo único que necesitan las fuerzas de una partícula). */
void mc_planets_at(const McPlanetSystem *s, double t, double off, double *pos, double *vel, int sun_vel_only);
/* Posición (y velocidad, con with_vel) del cuerpo k en t + off: out[0..2] (y out[3..5]). */
void mc_planets_body_at(const McPlanetSystem *s, double t, double off, int k, double *out, int with_vel);
/* Estado baricéntrico actual (3n posiciones y 3n velocidades). */
void mc_planets_state(const McPlanetSystem *s, double *x, double *v);
void mc_planets_helio_state(const McPlanetSystem *s, int k, double out[6]);
double mc_planets_energy(const McPlanetSystem *s);
double mc_planets_hill(const McPlanetSystem *s, int k, double r);   /* radio de Hill a la distancia r */

#endif
