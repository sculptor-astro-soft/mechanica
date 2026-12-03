/* Mechanica — una corrida terminada (o a medias) leída de su carpeta, para las vistas: los tiempos de las muestras,
 * los elementos de cada partícula y de cada planeta, los encuentros y las resonancias.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_RUNDATA_H
#define MC_RUNDATA_H

#include "../core/consts.h"
#include "../core/json.h"
#include "../core/resonance.h"
#include "../core/run.h"

/* Elementos heliocéntricos en las muestras (au; ángulos en radianes); NaN donde la partícula ya no existe. */
typedef struct {
    int object, clone, n;          /* n: muestras escritas */
    char fate[16];
    float *a, *e, *i, *node, *peri, *m, *qmin;
    McResonance *res;
    int nres;
} RdParticle;

typedef struct {
    McBodyId body;
    float *a, *e, *i, *node, *peri, *lambda;   /* λ: longitud media */
    double a_mean;
} RdPlanet;

typedef struct {
    int particle, object, clone, collision;
    McBodyId body;
    double jd, dmin, vrel, a0, e0, q0, i0, a1, e1, q1, i1;
    double rel[6];
} RdEncounter;

typedef struct {
    char dir[1024], title[160];
    int problem;                   /* McProblem */
    McBodyId planet3;
    int circular3;
    int nobj;
    char (*names)[128];
    int *comet;
    int ns;
    double *jd;
    int np;
    RdParticle *p;
    int npl;
    RdPlanet *pl;
    int nenc;
    RdEncounter *enc;
    double bytes;
    int done;                      /* summary.json existe */
} RunData;

/* Lee la carpeta; NULL si no hay run.json. Lo que falte (muestras, planetas) queda vacío. */
RunData *rd_load(const char *dir, char *err, int errlen);
void rd_free(RunData *r);

/* Índice del planeta en la corrida (−1 si no está). */
int rd_planet(const RunData *r, McBodyId b);
/* La partícula nominal de un objeto (−1 si no hay). */
int rd_nominal(const RunData *r, int object);
/* Año (con fracción) de un JD. */
double rd_year(double jd);
/* Fecha AAAA-MM-DD de un JD (proléptico gregoriano). */
void rd_date(double jd, char *out, int len);

#endif
