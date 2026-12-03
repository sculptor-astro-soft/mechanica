/* Mechanica — una partícula sin masa (un objeto o un clon) integrada con su propio IAS15, que lee el Sol y los
 * planetas de la salida densa del sistema planetario. En el camino encuentra sus encuentros, choques y eyección, y
 * entrega una muestra en cada tiempo de guardado. Portado de Orbit Lab (engine/Particle.kt).
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_PARTICLE_H
#define MC_PARTICLE_H

#include "forces.h"
#include "ias15.h"
#include "kepler.h"
#include "planets.h"

typedef enum { MC_ACTIVE, MC_FATE_SUN, MC_FATE_PLANET, MC_FATE_EJECTED } McFate;

/* Un paso cerca de un cuerpo: tiempo del mínimo (JD TDB), distancia (au), velocidad relativa (km/s) y la órbita
 * heliocéntrica antes y después; rel: posición (au) y velocidad (au/d) relativas al cuerpo en el mínimo. */
typedef struct {
    McBodyId body;
    double jd, d_min, v_rel_kms;
    double a0, e0, q0, i0, a1, e1, q1, i1;
    double rel[6];
} McEncounter;

/* Reglas de los eventos: encuentro = paso a menos de hill_factor radios de Hill; eyección más allá de r_max (au). */
typedef struct { double hill_factor, r_max; int max_records; } McEventRules;

#define MC_RULES_DEFAULT ((McEventRules){ 3.0, 1000.0, 400 })

/* Una muestra: tiempo (JD), estado heliocéntrico (au, au/d), elementos osculadores heliocéntricos y, en el
 * intervalo desde la muestra anterior, la q más baja y la e más alta vistas en los pasos. */
typedef struct {
    int index;           /* número de muestra */
    double jd;
    double helio[6];
    McOsc osc;
    double q_min, e_max;
} McSample;

typedef void (*McSampleSink)(void *ctx, int particle, const McSample *s);

typedef struct McParticle McParticle;

/* state: baricéntrico en t0 (días desde el comienzo del sistema). ng: NULL o las fuerzas no gravitacionales.
 * Las muestras van en t_sample0 + k·dt_sample (k = 0 … n_samples − 1). */
McParticle *mc_particle_new(int index, double t0, const double state[6], const McNonGrav *ng, int gr,
                            const McPlanetSystem *sys, McEventRules rules, double t_sample0, double dt_sample,
                            int n_samples, McSampleSink sink, void *sink_ctx, double epsilon);
void mc_particle_free(McParticle *p);

void mc_particle_advance_to(McParticle *p, double t_end);
void mc_particle_set_max_step(McParticle *p, double days);
McFate mc_particle_fate(const McParticle *p);
McBodyId mc_particle_fate_body(const McParticle *p);
double mc_particle_fate_jd(const McParticle *p);
double mc_particle_time(const McParticle *p);
long mc_particle_force_calls(const McParticle *p);
void mc_particle_state(const McParticle *p, double out[6]);   /* baricéntrico */
int mc_particle_samples_written(const McParticle *p);
/* Los encuentros registrados (hasta rules.max_records) y la cuenta de todos por cuerpo del sistema. */
int mc_particle_encounters(const McParticle *p, const McEncounter **list);
int mc_particle_encounter_count(const McParticle *p, int k);
const McEncounter *mc_particle_closest(const McParticle *p, int k);

#endif
