/* Mechanica — una corrida: los objetos (cada uno con sus clones), el problema (2, 3 o N cuerpos), el intervalo, qué
 * se guarda y cada cuánto. Los planetas avanzan por tramos con IAS15 y, en cada tramo, cada partícula los sigue con
 * su propio IAS15 leyendo la salida densa; las partículas son independientes, así que se reparten en hilos y el
 * resultado no depende de cuántos se usen. Antes de empezar, las órbitas que vienen en otra época se llevan a la
 * época común integrándolas con los planetas. Portado de Orbit Lab (engine/Run.kt) y ampliado para escritorio.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_RUN_H
#define MC_RUN_H

#include "orbit.h"
#include "particle.h"
#include "planets.h"

#define MC_CLONES_MAX_RUN 100   /* clones por objeto, a lo sumo */

typedef enum { MC_PROBLEM_TWO, MC_PROBLEM_THREE, MC_PROBLEM_N } McProblem;

/* Qué se guarda de cada objeto y clon en cada muestra (además del tiempo, JD TDB). */
enum {
    MC_OUT_ASTEROIDAL = 1 << 0,   /* a e i Ω ω M (au, grados) */
    MC_OUT_COMETARY   = 1 << 1,   /* q e i Ω ω T (au, grados, JD del perihelio) */
    MC_OUT_CARTESIAN  = 1 << 2,   /* x y z vx vy vz heliocéntricos (au, au/d; eclíptica J2000) */
    MC_OUT_EXTREMES   = 1 << 3,   /* q mínima y e máxima desde la muestra anterior */
    MC_OUT_TISSERAND  = 1 << 4,   /* T_J */
};
#define MC_OUT_ELEMENTS (MC_OUT_ASTEROIDAL | MC_OUT_COMETARY)   /* los dos: a q e i ω Ω M T, sin repetir */
#define MC_OUT_DEFAULT (MC_OUT_ASTEROIDAL | MC_OUT_EXTREMES | MC_OUT_TISSERAND)

typedef enum { MC_FORMAT_CSV, MC_FORMAT_BIN64, MC_FORMAT_BIN32 } McFormat;

typedef struct {
    double interval_days;   /* cada cuánto se guarda (independiente del paso del integrador) */
    unsigned fields;        /* MC_OUT_* */
    McFormat format;
    int energy;             /* energy.csv: energía del sistema y su error relativo */
    int planets;            /* planets.csv: elementos de los planetas */
} McOutput;

typedef struct {
    char name[128], des[64];
    int comet;
    McOrbit orbit;
    int clones;
    McCloneMode clone_mode;
    int use_ng;
    double ng_years;        /* años con fuerzas no gravitacionales (NaN = toda la corrida) */
} McObjectSpec;

typedef struct {
    char title[128];            /* el nombre de la corrida («Integración 3» si no se pone) */
    McObjectSpec *objects;
    int nobjects;
    McProblem problem;
    McPerturbers perturbers;    /* N cuerpos */
    McBodyId planet3;           /* 3 cuerpos: el planeta */
    int circular3;              /* 3 cuerpos: el planeta en órbita circular (el restringido circular) */
    int gr;                     /* 1PN del Sol (siempre en N cuerpos) */
    double years;               /* negativo: hacia el pasado (en 2 cuerpos no cuenta: un período) */
    double step_days;           /* paso del integrador (días); NaN = el recomendado. En IAS15 es el paso máximo */
    double start;               /* JD TDB; NaN = la época del primer objeto */
    McOutput out;
    McEventRules rules;
    double epsilon;
    unsigned long long seed;
    int threads;                /* 0 = todos los procesadores */
    int want_horizons;          /* pedir a Horizons los planetas del comienzo antes de correr */
    int have_planet_states;     /* estados de Horizons en planet_states */
    double planet_states[MC_NBODIES][6];
} McRunConfig;

void mc_run_config_default(McRunConfig *c);
void mc_run_config_free(McRunConfig *c);
/* Los perturbadores efectivos según el problema. */
McPerturbers mc_run_perturbers(const McRunConfig *c);
int mc_run_particles(const McRunConfig *c);      /* objetos + clones */
double mc_run_t0(const McRunConfig *c);          /* JD del comienzo */
/* Días que se integran, con signo. En 2 cuerpos no se integra un tiempo dado sino una vuelta: un período (el más
 * largo de los objetos) o, en una hipérbola, de 30 ua de ida a 30 ua de vuelta. */
double mc_run_span_days(const McRunConfig *c);
/* El paso más largo con el que la corrida sale bien: 1/20 del período orbital más corto entre los planetas que se
 * integran y los objetos (con IAS15; cada integrador tendrá su fracción). Se puede elegir uno más chico para más precisión. En which
 * (si no es NULL) queda de quién es ese período: un McBodyId, o MC_NBODIES + k para el objeto k. */
double mc_run_recommended_step(const McRunConfig *c, int *which);
double mc_run_step(const McRunConfig *c);        /* el paso que se usa: el pedido, nunca más largo que el recomendado */
double mc_run_interval(const McRunConfig *c);    /* cada cuánto se guarda (días): nunca menos que el paso */
/* El intervalo de guardado propuesto: diez pasos, pero no más de 5000 muestras por partícula. */
double mc_run_default_interval(const McRunConfig *c);
int mc_run_samples(const McRunConfig *c);        /* muestras por partícula */
int mc_run_columns(unsigned fields);             /* columnas por muestra, el tiempo incluido */
/* Espacio en disco que ocupará la corrida (bytes): las muestras de todas las partículas, energía y planetas. */
double mc_run_estimate_bytes(const McRunConfig *c);

/* Compartido con quien llama mientras corre: cancelar y pausar. */
typedef struct { volatile int cancelled, paused; } McRunControl;

typedef struct {
    double jd, fraction;
    int active, total, encounters, collisions, ejections, sun_impacts;
    double wall_s, eta_s;    /* eta < 0: todavía no se sabe */
    const char *phase;       /* "prepare", "run", "done" */
} McProgress;

typedef void (*McProgressFn)(void *ctx, const McProgress *p);

/* Corre y escribe todo en dir (que tiene que existir): las muestras (p0001.csv o .bin, una por partícula),
 * encounters.csv, energy.csv, planets.csv y summary.json. 0 bien, 1 cancelada, −1 error (mensaje en err). */
int mc_run(const McRunConfig *c, const char *dir, McRunControl *ctl, McProgressFn fn, void *ctx, char *err, int errlen);

/* run.json: la corrida completa (con las órbitas), para repetirla o correrla con --run. */
int mc_run_config_write(const McRunConfig *c, const char *path);
int mc_run_config_read(McRunConfig *c, const char *path, char *err, int errlen);

#endif
