/* Mechanica — una corrida. Ver run.h.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "run.h"
#include "kepler.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define AP_JUPITER 5.2026   /* semieje de Júpiter para T_J */

void mc_run_config_default(McRunConfig *c)
{
    memset(c, 0, sizeof *c);
    c->problem = MC_PROBLEM_N;
    c->perturbers.planets = MC_ALL_PLANETS;
    c->planet3 = MC_JUPITER;
    c->circular3 = 1;
    c->gr = 1;
    c->years = 100;
    c->step_days = NAN;
    c->start = NAN;
    c->out.interval_days = NAN;     /* NaN: unas ocho muestras por órbita, entre 500 y 4000 */
    c->out.fields = MC_OUT_DEFAULT;
    c->out.format = MC_FORMAT_CSV;
    c->out.energy = 1;
    c->out.planets = 1;
    c->rules = MC_RULES_DEFAULT;
    c->epsilon = 1e-9;
    c->seed = 1;
}

void mc_run_config_free(McRunConfig *c)
{
    free(c->objects);
    c->objects = NULL;
    c->nobjects = 0;
}

McPerturbers mc_run_perturbers(const McRunConfig *c)
{
    McPerturbers p = c->perturbers;
    if (c->problem == MC_PROBLEM_TWO) { p.planets = 0; p.moon = 0; p.pure = 1; }
    else if (c->problem == MC_PROBLEM_THREE) {
        McBodyId b = c->planet3 == MC_EMB || c->planet3 == MC_MOON ? MC_EARTH : c->planet3;
        p.planets = 1u << b; p.moon = 0; p.pure = 1;
    } else p.pure = 0;
    return p;
}

int mc_run_particles(const McRunConfig *c)
{
    if (c->problem == MC_PROBLEM_TWO) return c->nobjects;   /* en 2 cuerpos no hay clones */
    int n = 0;
    for (int k = 0; k < c->nobjects; k++) n += 1 + (c->objects[k].orbit.ncov >= 6 ? c->objects[k].clones : 0);
    return n;
}

/* El tiempo de 30 ua de ida a 30 ua de vuelta de una hipérbola (días), y su mitad desde el perihelio en *half. */
static double hyperbola_span(const McOrbit *o, double *half)
{
    double a = o->q / (1 - o->e);                    /* negativo */
    double coshh = (1 - 30.0 / a) / o->e;
    double h = coshh > 1 ? log(coshh + sqrt(coshh * coshh - 1)) : 0;
    double m = o->e * sinh(h) - h, n = sqrt(MC_GM_SUN / (-a * a * a));
    *half = m / n;
    return 2 * *half;
}

double mc_run_t0(const McRunConfig *c)
{
    if (!isnan(c->start)) return c->start;
    if (!c->nobjects) return MC_J2000;
    const McOrbit *o = &c->objects[0].orbit;
    if (c->problem == MC_PROBLEM_TWO && o->e >= 1) {
        double half;
        hyperbola_span(o, &half);
        return o->tp - half;
    }
    return o->epoch;
}

double mc_run_span_days(const McRunConfig *c)
{
    if (c->problem != MC_PROBLEM_TWO) return c->years * MC_YEAR_D;
    double span = 0;
    for (int k = 0; k < c->nobjects; k++) {
        const McOrbit *o = &c->objects[k].orbit;
        double half, s = o->e < 1 ? mc_period(MC_GM_SUN, o->q / (1 - o->e)) : hyperbola_span(o, &half);
        if (s > span) span = s;
    }
    return span > 0 ? span : MC_YEAR_D;
}

/* Períodos medios de los planetas (días), para el paso recomendado. */
static double planet_period(McBodyId b)
{
    switch (b) {
    case MC_MERCURY: return 87.969;
    case MC_VENUS: return 224.701;
    case MC_EARTH: case MC_EMB: return 365.256;
    case MC_MOON: return 27.322;
    case MC_MARS: return 686.98;
    case MC_JUPITER: return 4332.59;
    case MC_SATURN: return 10759.22;
    case MC_URANUS: return 30688.5;
    case MC_NEPTUNE: return 60182.0;
    default: return INFINITY;
    }
}

double mc_run_recommended_step(const McRunConfig *c, int *which)
{
    double pmin = INFINITY;
    int who = -1;
    McPerturbers p = mc_run_perturbers(c);
    McBodyId ids[MC_NBODIES];
    double gms[MC_NBODIES];
    int nb = mc_perturbers_bodies(&p, ids, gms);
    for (int k = 1; k < nb; k++)
        if (planet_period(ids[k]) < pmin) { pmin = planet_period(ids[k]); who = ids[k]; }
    for (int k = 0; k < c->nobjects; k++) {
        const McOrbit *o = &c->objects[k].orbit;
        /* el período, o en una hipérbola la escala de tiempo del perihelio */
        double per = o->e < 1 ? mc_period(MC_GM_SUN, o->q / (1 - o->e)) : mc_period(MC_GM_SUN, o->q);
        if (per < pmin) { pmin = per; who = MC_NBODIES + k; }
    }
    if (which) *which = who;
    /* 2 cuerpos: una sola vuelta, que además se anima; 1000 pasos por vuelta no cuestan nada */
    if (c->problem == MC_PROBLEM_TWO) return isfinite(pmin) ? pmin / 1000 : 1;
    return isfinite(pmin) ? pmin / 20 : 10;
}

double mc_run_step(const McRunConfig *c)
{
    double rec = mc_run_recommended_step(c, NULL);
    return c->step_days > 0 && c->step_days < rec ? c->step_days : rec;
}

double mc_run_default_interval(const McRunConfig *c)
{
    double span = fabs(mc_run_span_days(c)), step = mc_run_step(c);
    double v = fmax(10 * step, span / 5000);
    return span > 0 ? fmin(v, span) : v;
}

/* El intervalo de guardado: el pedido o el propuesto; nunca menos que el paso. En 2 cuerpos, unas 400 muestras de la
 * vuelta (para la animación). */
double mc_run_interval(const McRunConfig *c)
{
    double span = fabs(mc_run_span_days(c)), step = mc_run_step(c);
    /* 2 cuerpos: se guarda cada paso (unas 1000 muestras de la vuelta, para la animación) */
    if (c->problem == MC_PROBLEM_TWO && !(c->out.interval_days > 0)) return fmin(step, span);
    if (c->out.interval_days > 0) {
        double v = fmax(c->out.interval_days, step);
        return span > 0 ? fmin(v, span) : v;
    }
    return mc_run_default_interval(c);
}

int mc_run_samples(const McRunConfig *c)
{
    double span = fabs(mc_run_span_days(c));
    return (int)floor(span / mc_run_interval(c) + 1e-6) + 1;
}

/* ------------------------------------------------------------------ columnas */

enum { COL_JD, COL_A, COL_Q, COL_E, COL_I, COL_NODE, COL_PERI, COL_M, COL_TP, COL_X, COL_Y, COL_Z, COL_VX, COL_VY, COL_VZ,
       COL_QMIN, COL_EMAX, COL_TJ, COL_N };
static const char *COL_NAMES[COL_N] = { "jd_tdb", "a_au", "q_au", "e", "i_deg", "node_deg", "peri_deg", "M_deg", "tp_jd",
                                        "x_au", "y_au", "z_au", "vx_au_d", "vy_au_d", "vz_au_d", "qmin_au", "emax", "TJ" };

static int columns(unsigned f, int *cols)
{
    int n = 0;
    cols[n++] = COL_JD;
    /* en el orden de element.out de Mercury: a (o q) e i ω Ω M (o T); los dos juntos sin repetir e i ω Ω */
    int ast = f & MC_OUT_ASTEROIDAL, com = f & MC_OUT_COMETARY;
    if (ast) cols[n++] = COL_A;
    if (com) cols[n++] = COL_Q;
    if (ast || com) { cols[n++] = COL_E; cols[n++] = COL_I; cols[n++] = COL_PERI; cols[n++] = COL_NODE; }
    if (ast) cols[n++] = COL_M;
    if (com) cols[n++] = COL_TP;
    if (f & MC_OUT_CARTESIAN) for (int k = COL_X; k <= COL_VZ; k++) cols[n++] = k;
    if (f & MC_OUT_EXTREMES) { cols[n++] = COL_QMIN; cols[n++] = COL_EMAX; }
    if (f & MC_OUT_TISSERAND) cols[n++] = COL_TJ;
    return n;
}

int mc_run_columns(unsigned fields)
{
    int cols[COL_N];
    return columns(fields, cols);
}

double mc_run_estimate_bytes(const McRunConfig *c)
{
    double ns = mc_run_samples(c), np = mc_run_particles(c);
    int nc = mc_run_columns(c->out.fields);
    /* CSV: unos 19 caracteres por número de 15 cifras con su separador; el tiempo, unos 18 */
    double per = c->out.format == MC_FORMAT_CSV ? 18 + (nc - 1) * 19.5 : c->out.format == MC_FORMAT_BIN64 ? nc * 8.0 : 8 + (nc - 1) * 4.0;
    double bytes = ns * np * per;
    McPerturbers p = mc_run_perturbers(c);
    McBodyId ids[MC_NBODIES];
    double gms[MC_NBODIES];
    int nb = mc_perturbers_bodies(&p, ids, gms);
    if (c->out.energy) bytes += ns * 48;
    if (c->out.planets) bytes += ns * (nb - 1) * (16 + 6 * 19.5);
    bytes += np * 2000;   /* encuentros y resumen, en promedio */
    return bytes;
}

static double tisserand_of(const McOsc *o) { return mc_tisserand(o->a, o->e, o->i, AP_JUPITER); }

/* El paso por el perihelio (JD) desde los elementos osculadores en jd. */
static double tp_of(const McOsc *o, double jd)
{
    if (o->e < 1) {
        double n = sqrt(MC_GM_SUN / (o->a * o->a * o->a));
        double m = o->m > MC_PI ? o->m - MC_TWO_PI : o->m;   /* el perihelio más cercano */
        return jd - m / n;
    }
    if (o->e > 1) {
        double aa = -o->a;
        double n = sqrt(MC_GM_SUN / (aa * aa * aa));
        return jd - o->m / n;
    }
    return NAN;
}

static double value(int col, const McSample *s)
{
    const McOsc *o = &s->osc;
    switch (col) {
    case COL_JD: return s->jd;
    case COL_A: return o->a;
    case COL_Q: return o->q;
    case COL_E: return o->e;
    case COL_I: return o->i / MC_DEG;
    case COL_NODE: return o->node / MC_DEG;
    case COL_PERI: return o->peri / MC_DEG;
    case COL_M: return o->m / MC_DEG;
    case COL_TP: return tp_of(o, s->jd);
    case COL_X: case COL_Y: case COL_Z: case COL_VX: case COL_VY: case COL_VZ: return s->helio[col - COL_X];
    case COL_QMIN: return s->q_min;
    case COL_EMAX: return s->e_max;
    case COL_TJ: return tisserand_of(o);
    default: return NAN;
    }
}

/* ------------------------------------------------------------------ escritura de las muestras */

typedef struct {
    FILE **files;
    int np, ncols;
    int cols[COL_N];
    McFormat format;
    /* en memoria, para el resumen: la última muestra de cada partícula */
    McSample *last;
} Writer;

static void sink(void *ctx, int particle, const McSample *s)
{
    Writer *w = ctx;
    FILE *f = w->files[particle];
    w->last[particle] = *s;
    if (!f) return;
    if (w->format == MC_FORMAT_CSV) {
        fprintf(f, "%.9f", s->jd);
        for (int k = 1; k < w->ncols; k++) fprintf(f, ",%.15g", value(w->cols[k], s));
        fputc('\n', f);
    } else if (w->format == MC_FORMAT_BIN64) {
        double row[COL_N];
        for (int k = 0; k < w->ncols; k++) row[k] = value(w->cols[k], s);
        fwrite(row, sizeof(double), (size_t)w->ncols, f);
    } else {
        double jd = s->jd;
        float row[COL_N];
        for (int k = 1; k < w->ncols; k++) row[k] = (float)value(w->cols[k], s);
        fwrite(&jd, sizeof jd, 1, f);
        fwrite(row + 1, sizeof(float), (size_t)(w->ncols - 1), f);
    }
}

/* ------------------------------------------------------------------ preparación: todo a la época común */

typedef struct {
    int object, clone;
    McOrbit orbit;
    int has_ng;
    McNonGrav ng;
    double helio[6];
} Start;

static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

/* El estado heliocéntrico en jd0 de cada objeto y clon. Las órbitas dadas en otra época se llevan a jd0 integrándolas
 * con los planetas de esa época (VSOP87/ELP), sin eventos. */
static int prepare(const McRunConfig *c, double jd0, Start **out, McRunControl *ctl)
{
    int n = mc_run_particles(c), k = 0;
    Start *st = calloc((size_t)n, sizeof *st);
    McOrbit *tmp = malloc(sizeof(McOrbit) * (MC_CLONES_MAX_RUN + 1));
    for (int oi = 0; oi < c->nobjects; oi++) {
        const McObjectSpec *o = &c->objects[oi];
        int two = c->problem == MC_PROBLEM_TWO;     /* 2 cuerpos: el Sol y el objeto, nada más */
        int use_ng = !two && o->use_ng && o->orbit.has_ng && mc_nongrav_active(&o->orbit.ng);
        double until = isnan(o->ng_years) ? NAN : o->ng_years * MC_YEAR_D;
        st[k].object = oi; st[k].clone = 0; st[k].orbit = o->orbit;
        st[k].has_ng = use_ng;
        if (use_ng) { st[k].ng = o->orbit.ng; st[k].ng.until_days = until; }
        k++;
        int nc = !two && o->orbit.ncov >= 6 ? o->clones : 0;
        if (nc > MC_CLONES_MAX_RUN) nc = MC_CLONES_MAX_RUN;
        int made = mc_clones_make(&o->orbit, nc, o->clone_mode, c->seed + (unsigned long long)oi, 3.0, tmp);
        for (int q = 0; q < made; q++) {
            st[k].object = oi; st[k].clone = q + 1; st[k].orbit = tmp[q];
            st[k].has_ng = use_ng;
            if (use_ng) { st[k].ng = tmp[q].ng; st[k].ng.until_days = until; }
            k++;
        }
    }
    free(tmp);
    n = k;
    /* las épocas distintas */
    double *ep = malloc(sizeof(double) * (size_t)(n ? n : 1));
    for (int i = 0; i < n; i++) ep[i] = st[i].orbit.epoch;
    qsort(ep, (size_t)n, sizeof(double), cmp_double);
    McPerturbers per = mc_run_perturbers(c);
    int circular = c->problem == MC_PROBLEM_THREE && c->circular3;
    for (int i = 0; i < n; i++) {
        if (i > 0 && ep[i] == ep[i - 1]) continue;
        double epoch = ep[i];
        if (fabs(epoch - jd0) < 1e-6) {
            for (int q = 0; q < n; q++) if (st[q].orbit.epoch == epoch) mc_orbit_helio_state(&st[q].orbit, st[q].helio);
            continue;
        }
        McPlanetSystem *sys = mc_planets_new(&per, epoch, c->gr, c->epsilon, NULL, circular);
        mc_planets_set_max_step(sys, mc_run_step(c));
        double bx[3 * MC_NBODIES], bv[3 * MC_NBODIES];
        mc_planets_state(sys, bx, bv);
        int m = 0;
        McParticle **ps = calloc((size_t)n, sizeof *ps);
        int *who = calloc((size_t)n, sizeof *who);
        for (int q = 0; q < n; q++) {
            if (st[q].orbit.epoch != epoch) continue;
            double h[6], b[6];
            mc_orbit_helio_state(&st[q].orbit, h);
            for (int j = 0; j < 3; j++) { b[j] = h[j] + bx[j]; b[3 + j] = h[3 + j] + bv[j]; }
            McEventRules none = { 0.0, 1e9, 0 };
            ps[m] = mc_particle_new(q, 0, b, st[q].has_ng ? &st[q].ng : NULL, c->gr, sys, none, 0, 1, 0, NULL, NULL, c->epsilon);
            mc_particle_set_max_step(ps[m], mc_run_step(c));
            who[m++] = q;
        }
        double target = jd0 - epoch, t = 0;
        while (fabs(target - t) > 1e-9 && !(ctl && ctl->cancelled)) {
            mc_planets_new_stretch(sys);
            mc_planets_advance(sys, target, 3000);
            for (int q = 0; q < m; q++) mc_particle_advance_to(ps[q], mc_planets_to(sys));
            t = mc_planets_to(sys);
        }
        mc_planets_state(sys, bx, bv);
        for (int q = 0; q < m; q++) {
            double b[6];
            mc_particle_state(ps[q], b);
            for (int j = 0; j < 3; j++) { st[who[q]].helio[j] = b[j] - bx[j]; st[who[q]].helio[3 + j] = b[3 + j] - bv[j]; }
            mc_particle_free(ps[q]);
        }
        free(ps);
        free(who);
        mc_planets_free(sys);
    }
    free(ep);
    *out = st;
    return n;
}

/* ------------------------------------------------------------------ hilos */

/* Los hilos toman la próxima partícula libre (no una lista fija): un clon en pleno encuentro cuesta cientos de veces
 * más que los otros, y con una lista fija un hilo terminaba y el otro seguía solo. */
typedef struct {
    McParticle **ps;
    int *active, nactive;
    int *next;               /* la próxima partícula libre, compartida por los hilos del tramo */
    double t_end;
} Job;

static void *worker(void *arg)
{
    Job *j = arg;
    for (;;) {
        int k = __sync_fetch_and_add(j->next, 1);
        if (k >= j->nactive) break;
        mc_particle_advance_to(j->ps[j->active[k]], j->t_end);
    }
    return NULL;
}

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

static double energy_at(const McPlanetSystem *sys, const double *x, const double *v)
{
    int n = mc_planets_n(sys);
    const double *gm = mc_planets_gm(sys);
    double e = 0;
    for (int i = 0; i < n; i++) {
        e += 0.5 * gm[i] * (v[3 * i] * v[3 * i] + v[3 * i + 1] * v[3 * i + 1] + v[3 * i + 2] * v[3 * i + 2]);
        for (int k = i + 1; k < n; k++) {
            double dx = x[3 * k] - x[3 * i], dy = x[3 * k + 1] - x[3 * i + 1], dz = x[3 * k + 2] - x[3 * i + 2];
            e -= gm[i] * gm[k] / sqrt(dx * dx + dy * dy + dz * dz);
        }
    }
    return e;
}

static const char *fate_key(McFate f)
{
    return f == MC_FATE_SUN ? "sun" : f == MC_FATE_PLANET ? "planet" : f == MC_FATE_EJECTED ? "ejected" : "active";
}

static void json_str_out(FILE *f, const char *s)
{
    fputc('"', f);
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') fputc('\\', f);
        if ((unsigned char)*s < 0x20) { fprintf(f, "\\u%04x", *s); continue; }
        fputc(*s, f);
    }
    fputc('"', f);
}

/* Un tramo de los planetas desde ta (con unos miles de pasos, pero no mucho más de 1/200 de la integración, para
 * que el avance sea parejo), escribiendo la energía y los elementos de los planetas en las muestras que caen
 * adentro. Devuelve dónde terminó. */
static double planets_stretch(McPlanetSystem *sys, double ta, double span, double dir_sgn, int *next, int ns, double dts,
                              double jd0, double e0, FILE *fe, FILE *fp, double *pos, double *vel, int nb)
{
    mc_planets_new_stretch(sys);
    double cap = ta + span / 200.0;
    mc_planets_advance(sys, fabs(cap - ta) < fabs(span - ta) ? cap : span, 3000);
    double tb = mc_planets_to(sys);
    while (*next < ns) {
        double ts = *next * dts;
        int inside = *next == 0 ? 1 : ((ts - ta) * dir_sgn > 1e-12 && (tb - ts) * dir_sgn >= -1e-9);
        if (!inside) break;
        mc_planets_at(sys, ts, 0, pos, vel, 0);
        if (fe) {
            double en = energy_at(sys, pos, vel);
            fprintf(fe, "%.9f,%.17g,%.3e\n", jd0 + ts, en, (en - e0) / e0);
        }
        if (fp)
            for (int k = 1; k < nb; k++) {
                double h[6];
                for (int j = 0; j < 3; j++) { h[j] = pos[3 * k + j] - pos[j]; h[3 + j] = vel[3 * k + j] - vel[j]; }
                McOsc o = mc_elements(mc_planets_gm(sys)[0] + mc_planets_gm(sys)[k], h);
                fprintf(fp, "%.9f,%s,%.15g,%.15g,%.15g,%.15g,%.15g,%.15g,%.15g,%.15g,%.15g,%.15g,%.15g,%.15g\n", jd0 + ts,
                        MC_BODIES[mc_planets_body(sys, k)].key, o.a, o.e, o.i / MC_DEG, o.node / MC_DEG,
                        o.peri / MC_DEG, o.m / MC_DEG, h[0], h[1], h[2], h[3], h[4], h[5]);
            }
        (*next)++;
    }
    return tb;
}

int mc_run(const McRunConfig *c, const char *dir, McRunControl *ctl, McProgressFn fn, void *ctx, char *err, int errlen)
{
    double wall0 = now_s();
    if (c->nobjects <= 0) { snprintf(err, (size_t)errlen, "la integración no tiene objetos"); return -1; }
    double jd0 = mc_run_t0(c);
    double span = mc_run_span_days(c);
    double dts = mc_run_interval(c) * (span >= 0 ? 1 : -1);
    double step = mc_run_step(c);
    int ns = mc_run_samples(c);
    McProgress pg = { jd0, 0, 0, mc_run_particles(c), 0, 0, 0, 0, 0, -1, "prepare" };
    if (fn) fn(ctx, &pg);

    Start *st = NULL;
    int np = prepare(c, jd0, &st, ctl);
    if (ctl && ctl->cancelled) { free(st); return 1; }

    McPerturbers per = mc_run_perturbers(c);
    int circular = c->problem == MC_PROBLEM_THREE && c->circular3;
    McPlanetSystem *sys = mc_planets_new(&per, jd0, c->gr, c->epsilon,
                                         c->have_planet_states ? (const double (*)[6])c->planet_states : NULL, circular);
    int nb = mc_planets_n(sys);
    mc_planets_set_max_step(sys, step);
    double bx[3 * MC_NBODIES], bv[3 * MC_NBODIES];
    mc_planets_state(sys, bx, bv);

    /* los archivos de las muestras: uno por partícula */
    Writer w = { 0 };
    w.np = np;
    w.ncols = columns(c->out.fields, w.cols);
    w.format = c->out.format;
    w.files = calloc((size_t)np, sizeof(FILE *));
    w.last = calloc((size_t)np, sizeof(McSample));
    char path[2048];
    for (int k = 0; k < np; k++) {
        snprintf(path, sizeof path, "%s/p%04d.%s", dir, k, c->out.format == MC_FORMAT_CSV ? "csv" : "bin");
        w.files[k] = fopen(path, c->out.format == MC_FORMAT_CSV ? "w" : "wb");
        if (!w.files[k]) {
            snprintf(err, (size_t)errlen, "no se puede escribir %s", path);
            for (int q = 0; q < k; q++) fclose(w.files[q]);
            free(w.files); free(w.last); free(st); mc_planets_free(sys);
            return -1;
        }
        if (c->out.format == MC_FORMAT_CSV) {
            fprintf(w.files[k], "# %s%s%d\n", c->objects[st[k].object].name, st[k].clone ? " clon " : " nominal",
                    st[k].clone);
            for (int q = 0; q < w.ncols; q++) fprintf(w.files[k], "%s%s", q ? "," : "", COL_NAMES[w.cols[q]]);
            fputc('\n', w.files[k]);
        }
    }

    /* las partículas leen una copia de los planetas: así el tramo siguiente se integra mientras ellas avanzan */
    McPlanetSystem *view = mc_planets_reader(sys);
    McParticle **ps = calloc((size_t)np, sizeof *ps);
    for (int k = 0; k < np; k++) {
        double b[6];
        for (int j = 0; j < 3; j++) { b[j] = st[k].helio[j] + bx[j]; b[3 + j] = st[k].helio[3 + j] + bv[j]; }
        ps[k] = mc_particle_new(k, 0, b, st[k].has_ng ? &st[k].ng : NULL, c->gr, view, c->rules, 0, dts, ns, sink, &w,
                                c->epsilon);
        mc_particle_set_max_step(ps[k], step);
    }

    /* energía y planetas en los mismos tiempos de guardado */
    FILE *fe = NULL, *fp = NULL;
    if (c->out.energy) {
        snprintf(path, sizeof path, "%s/energy.csv", dir);
        fe = fopen(path, "w");
        if (fe) fprintf(fe, "jd_tdb,energy_au2_d2_gm,rel_error\n");
    }
    if (c->out.planets && nb > 1) {
        snprintf(path, sizeof path, "%s/planets.csv", dir);
        fp = fopen(path, "w");
        if (fp) fprintf(fp, "jd_tdb,body,a_au,e,i_deg,node_deg,peri_deg,M_deg,x_au,y_au,z_au,vx_au_d,vy_au_d,vz_au_d\n");
    }
    double e0 = mc_planets_energy(sys);
    int next_sys_sample = 0;
    double *pos = malloc(sizeof(double) * 3 * MC_NBODIES), *vel = malloc(sizeof(double) * 3 * MC_NBODIES);
    double dir_sgn = span >= 0 ? 1 : -1;

    int threads = c->threads > 0 ? c->threads : (int)sysconf(_SC_NPROCESSORS_ONLN);
    if (threads < 1) threads = 1;
    int *active = malloc(sizeof(int) * (size_t)np);
    int rc = 0;
    double t = 0;
    /* el primer tramo de los planetas */
    double tb = planets_stretch(sys, 0, span, dir_sgn, &next_sys_sample, ns, dts, jd0, e0, fe, fp, pos, vel, nb);
    while ((span - t) * dir_sgn > 1e-9) {
        while (ctl && ctl->paused && !ctl->cancelled) usleep(200000);
        if (ctl && ctl->cancelled) { rc = 1; break; }
        /* las partículas avanzan en hilos sobre la copia del tramo [t, tb] ... */
        mc_planets_publish(view, sys);
        int na = 0;
        for (int k = 0; k < np; k++) if (mc_particle_fate(ps[k]) == MC_ACTIVE) active[na++] = k;
        int groups = threads < na ? threads : na;
        if (groups > 256) groups = 256;
        pthread_t th[256];
        int next_free = 0;
        Job job = { ps, active, na, &next_free, tb };
        for (int g = 0; g < groups; g++) pthread_create(&th[g], NULL, worker, &job);
        /* ... mientras este hilo integra los planetas en el tramo siguiente */
        double tn = tb;
        if ((span - tb) * dir_sgn > 1e-9)
            tn = planets_stretch(sys, tb, span, dir_sgn, &next_sys_sample, ns, dts, jd0, e0, fe, fp, pos, vel, nb);
        for (int g = 0; g < groups; g++) pthread_join(th[g], NULL);
        t = tb;
        tb = tn;
        /* avance */
        pg.jd = jd0 + t;
        pg.fraction = span != 0 ? fabs(t / span) : 1;
        pg.active = pg.encounters = pg.collisions = pg.ejections = pg.sun_impacts = 0;
        for (int k = 0; k < np; k++) {
            McFate f = mc_particle_fate(ps[k]);
            pg.active += f == MC_ACTIVE;
            pg.collisions += f == MC_FATE_PLANET;
            pg.ejections += f == MC_FATE_EJECTED;
            pg.sun_impacts += f == MC_FATE_SUN;
            for (int q = 1; q < nb; q++) pg.encounters += mc_particle_encounter_count(ps[k], q);
        }
        pg.wall_s = now_s() - wall0;
        pg.eta_s = pg.fraction > 0.002 ? pg.wall_s / pg.fraction * (1 - pg.fraction) : -1;
        pg.phase = "run";
        if (fn) fn(ctx, &pg);
    }
    for (int k = 0; k < np; k++) fclose(w.files[k]);
    if (fe) fclose(fe);
    if (fp) fclose(fp);

    /* los encuentros */
    snprintf(path, sizeof path, "%s/encounters.csv", dir);
    FILE *fc = fopen(path, "w");
    if (fc) {
        fprintf(fc, "particle,object,clone,body,jd_tdb,dmin_au,vrel_km_s,a_before,e_before,q_before,i_before_deg,"
                    "a_after,e_after,q_after,i_after_deg,collision,x_rel_au,y_rel_au,z_rel_au,vx_rel_au_d,vy_rel_au_d,"
                    "vz_rel_au_d\n");
        for (int k = 0; k < np; k++) {
            const McEncounter *el;
            int ne = mc_particle_encounters(ps[k], &el);
            for (int q = 0; q < ne; q++) {
                const McEncounter *e = &el[q];
                fprintf(fc, "%d,%d,%d,%s,%.9f,%.9g,%.6g,%.9g,%.9g,%.9g,%.7g,%.9g,%.9g,%.9g,%.7g,%d,%.12g,%.12g,%.12g,%.12g,"
                            "%.12g,%.12g\n", k, st[k].object,
                        st[k].clone, MC_BODIES[e->body].key, e->jd, e->d_min, e->v_rel_kms, e->a0, e->e0, e->q0,
                        e->i0 / MC_DEG, e->a1, e->e1, e->q1, e->i1 / MC_DEG,
                        e->d_min < MC_BODIES[e->body].radius_km / MC_AU_KM, e->rel[0], e->rel[1], e->rel[2], e->rel[3],
                        e->rel[4], e->rel[5]);
            }
        }
        fclose(fc);
    }

    /* el resumen */
    snprintf(path, sizeof path, "%s/summary.json", dir);
    FILE *fs = fopen(path, "w");
    long calls = mc_planets_force_calls(sys);
    for (int k = 0; k < np; k++) calls += mc_particle_force_calls(ps[k]);
    if (fs) {
        fprintf(fs, "{\n  \"program\": \"Mechanica\",\n  \"jd_start\": %.9f,\n  \"jd_end\": %.9f,\n  \"jd_reached\": %.9f,\n",
                jd0, jd0 + span, jd0 + t);
        fprintf(fs, "  \"cancelled\": %s,\n  \"wall_s\": %.3f,\n  \"force_calls\": %ld,\n", rc == 1 ? "true" : "false",
                now_s() - wall0, calls);
        fprintf(fs, "  \"planets_from\": \"%s\",\n", c->have_planet_states ? "horizons" : "vsop87a+elpmpp02");
        double erel = (mc_planets_energy(sys) - e0) / e0;
        if (isfinite(erel)) fprintf(fs, "  \"energy_rel_error\": %.3e,\n", erel);
        else fprintf(fs, "  \"energy_rel_error\": null,\n");   /* 2 cuerpos: sin planetas, sin energía del sistema */
        fprintf(fs, "  \"integrator\": \"IAS15\",\n  \"max_step_days\": %.9g,\n  \"recommended_step_days\": %.9g,\n", step,
                mc_run_recommended_step(c, NULL));
        fprintf(fs, "  \"bodies\": [");
        for (int k = 0; k < nb; k++) fprintf(fs, "%s\"%s\"", k ? ", " : "", MC_BODIES[mc_planets_body(sys, k)].key);
        fprintf(fs, "],\n  \"samples\": { \"count\": %d, \"interval_days\": %.9g, \"format\": \"%s\", \"columns\": [", ns,
                fabs(dts), c->out.format == MC_FORMAT_CSV ? "csv" : c->out.format == MC_FORMAT_BIN64 ? "float64" : "float32 (jd float64)");
        for (int q = 0; q < w.ncols; q++) fprintf(fs, "%s\"%s\"", q ? ", " : "", COL_NAMES[w.cols[q]]);
        fprintf(fs, "] },\n  \"particles\": [\n");
        for (int k = 0; k < np; k++) {
            McFate f = mc_particle_fate(ps[k]);
            fprintf(fs, "    { \"file\": \"p%04d.%s\", \"object\": %d, \"name\": ", k,
                    c->out.format == MC_FORMAT_CSV ? "csv" : "bin", st[k].object);
            json_str_out(fs, c->objects[st[k].object].name);
            fprintf(fs, ", \"clone\": %d, \"fate\": \"%s\"", st[k].clone, fate_key(f));
            if (f == MC_FATE_PLANET || f == MC_FATE_SUN)
                fprintf(fs, ", \"fate_body\": \"%s\"", MC_BODIES[mc_particle_fate_body(ps[k])].key);
            if (f != MC_ACTIVE) fprintf(fs, ", \"fate_jd\": %.6f", mc_particle_fate_jd(ps[k]));
            fprintf(fs, ", \"samples\": %d, \"encounters\": {", mc_particle_samples_written(ps[k]));
            int first = 1;
            for (int q = 1; q < nb; q++) {
                int cnt = mc_particle_encounter_count(ps[k], q);
                if (!cnt) continue;
                const McEncounter *cl = mc_particle_closest(ps[k], q);
                fprintf(fs, "%s\"%s\": { \"count\": %d, \"closest_au\": %.6g, \"closest_jd\": %.6f }", first ? "" : ", ",
                        MC_BODIES[mc_planets_body(sys, q)].key, cnt, cl ? cl->d_min : NAN, cl ? cl->jd : NAN);
                first = 0;
            }
            const McSample *ls = &w.last[k];
            fprintf(fs, "}, \"last\": { \"jd\": %.6f, \"a\": %.12g, \"e\": %.12g, \"i\": %.10g, \"q\": %.12g } }%s\n",
                    ls->jd, ls->osc.a, ls->osc.e, ls->osc.i / MC_DEG, ls->osc.q, k + 1 < np ? "," : "");
        }
        fprintf(fs, "  ]\n}\n");
        fclose(fs);
    }
    pg.phase = "done";
    pg.wall_s = now_s() - wall0;
    if (fn) fn(ctx, &pg);

    for (int k = 0; k < np; k++) mc_particle_free(ps[k]);
    free(ps); free(active); free(pos); free(vel); free(w.files); free(w.last); free(st);
    mc_planets_free(view);
    mc_planets_free(sys);
    return rc;
}
