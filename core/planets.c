/* Mechanica — el sistema planetario con salida densa. Ver planets.h.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "planets.h"
#include "ephem.h"
#include "forces.h"
#include "kepler.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static const McBodyId ORDER[8] = { MC_MERCURY, MC_VENUS, MC_EARTH, MC_MARS, MC_JUPITER, MC_SATURN, MC_URANUS, MC_NEPTUNE };

int mc_perturbers_bodies(const McPerturbers *p, McBodyId *ids, double *gms)
{
    int n = 0;
    ids[n] = MC_SUN;
    double gs = MC_GM_SUN;
    if (!p->pure && !(p->planets & (1u << MC_MERCURY))) gs += mc_gm(MC_BODIES[MC_MERCURY].gm_km);
    if (!p->pure && !(p->planets & (1u << MC_VENUS))) gs += mc_gm(MC_BODIES[MC_VENUS].gm_km);
    gms[n++] = gs;
    for (int i = 0; i < 8; i++) {
        McBodyId b = ORDER[i];
        if (!(p->planets & (1u << b))) continue;
        if (b == MC_EARTH) {
            if (p->moon) {
                ids[n] = MC_EARTH; gms[n++] = mc_gm(MC_BODIES[MC_EARTH].gm_km);
                ids[n] = MC_MOON; gms[n++] = mc_gm(MC_BODIES[MC_MOON].gm_km);
            } else { ids[n] = MC_EMB; gms[n++] = mc_gm(MC_BODIES[MC_EMB].gm_km); }
        } else { ids[n] = b; gms[n++] = mc_gm(MC_BODIES[b].gm_km); }
    }
    return n;
}

double mc_perturbers_shortest_period(const McPerturbers *p)
{
    unsigned s = p->planets;
    if (p->moon && (s & (1u << MC_EARTH))) return 27.32;
    if (s & (1u << MC_MERCURY)) return 87.97;
    if (s & (1u << MC_VENUS)) return 224.7;
    if (s & (1u << MC_EARTH)) return 365.25;
    if (s & (1u << MC_MARS)) return 687.0;
    if (s & (1u << MC_JUPITER)) return 4332.6;
    if (s & (1u << MC_SATURN)) return 10759.0;
    if (s & (1u << MC_URANUS)) return 30687.0;
    if (s & (1u << MC_NEPTUNE)) return 60190.0;
    return 365.25;
}

/* Un paso terminado: comienzo, largo y el polinomio de todos los cuerpos (x0 v0 a0 y b[7], n3 cada uno). */
typedef struct { double t0, t0_lo, dt; double *d; } Rec;

struct McPlanetSystem {
    int n, n3, gr;
    McBodyId ids[MC_NBODIES];
    double gm[MC_NBODIES];
    double jd0;
    McIas15 *ias;
    Rec *recs;
    int nrec, caprec;
    double *pool;        /* bloques de datos de los Rec (reutilizados entre tramos) */
    int pool_cap;
    double from, to;
    int reader;          /* una copia para leer (mc_planets_reader): no integra ni libera el IAS15 */
};

static void accel(void *ctx, double t, double off, const double *x, const double *v, double *a)
{
    (void)t; (void)off;
    McPlanetSystem *s = ctx;
    int n = s->n;
    memset(a, 0, sizeof(double) * (size_t)s->n3);
    for (int i = 0; i < n; i++)
        for (int k = i + 1; k < n; k++) {
            double dx = x[3 * k] - x[3 * i], dy = x[3 * k + 1] - x[3 * i + 1], dz = x[3 * k + 2] - x[3 * i + 2];
            double r2 = dx * dx + dy * dy + dz * dz, r3 = r2 * sqrt(r2);
            double fi = s->gm[k] / r3, fk = s->gm[i] / r3;
            a[3 * i] += fi * dx; a[3 * i + 1] += fi * dy; a[3 * i + 2] += fi * dz;
            a[3 * k] -= fk * dx; a[3 * k + 1] -= fk * dy; a[3 * k + 2] -= fk * dz;
        }
    if (s->gr)
        for (int k = 1; k < n; k++) {
            double r[3], u[3];
            for (int j = 0; j < 3; j++) { r[j] = x[3 * k + j] - x[j]; u[j] = v[3 * k + j] - v[j]; }
            mc_force_relativity(s->gm[0], r, u, a + 3 * k);
        }
}

/* La órbita circular de radio a (de s) en el plano de s, por la dirección de su posición. */
static void circularize(double s[6], double mu)
{
    McOsc o = mc_elements(mu, s);
    double a = o.a;
    double r = sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    double u[3] = { s[0] / r, s[1] / r, s[2] / r };
    double h[3] = { s[1] * s[5] - s[2] * s[4], s[2] * s[3] - s[0] * s[5], s[0] * s[4] - s[1] * s[3] };
    double hh = sqrt(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]);
    for (int j = 0; j < 3; j++) h[j] /= hh;
    double t[3] = { h[1] * u[2] - h[2] * u[1], h[2] * u[0] - h[0] * u[2], h[0] * u[1] - h[1] * u[0] };
    double vc = sqrt(mu / a);
    for (int j = 0; j < 3; j++) { s[j] = u[j] * a; s[3 + j] = t[j] * vc; }
}

McPlanetSystem *mc_planets_new(const McPerturbers *p, double jd0, int gr, double epsilon,
                               const double (*initial)[6], int circular)
{
    McPlanetSystem *s = calloc(1, sizeof *s);
    s->n = mc_perturbers_bodies(p, s->ids, s->gm);
    s->n3 = 3 * s->n;
    s->gr = gr;
    s->jd0 = jd0;
    s->ias = mc_ias_new(s->n3, accel, s, epsilon);
    double x[3 * MC_NBODIES] = { 0 }, v[3 * MC_NBODIES] = { 0 };
    for (int k = 1; k < s->n; k++) {
        double st[6];
        if (initial && !isnan(initial[s->ids[k]][0])) memcpy(st, initial[s->ids[k]], sizeof st);
        else mc_ephem_helio_state(s->ids[k], jd0, st);
        if (circular) circularize(st, s->gm[0] + s->gm[k]);
        for (int j = 0; j < 3; j++) { x[3 * k + j] = st[j]; v[3 * k + j] = st[3 + j]; }
    }
    /* al baricentro */
    double mt = 0, cx[3] = { 0 }, cv[3] = { 0 };
    for (int k = 0; k < s->n; k++) {
        mt += s->gm[k];
        for (int j = 0; j < 3; j++) { cx[j] += s->gm[k] * x[3 * k + j]; cv[j] += s->gm[k] * v[3 * k + j]; }
    }
    for (int k = 0; k < s->n; k++)
        for (int j = 0; j < 3; j++) { x[3 * k + j] -= cx[j] / mt; v[3 * k + j] -= cv[j] / mt; }
    mc_ias_init(s->ias, 0.0, x, v, mc_perturbers_shortest_period(p) / 100.0);
    s->ias->min_dt = 1e-6;
    return s;
}

McPlanetSystem *mc_planets_reader(const McPlanetSystem *s)
{
    McPlanetSystem *r = malloc(sizeof *r);
    *r = *s;
    r->reader = 1;
    r->recs = NULL; r->pool = NULL;
    r->nrec = r->caprec = 0;
    return r;
}

void mc_planets_publish(McPlanetSystem *r, const McPlanetSystem *s)
{
    size_t rs = (size_t)s->n3 * 10;
    if (r->caprec < s->nrec) {
        r->caprec = s->nrec;
        r->recs = realloc(r->recs, sizeof(Rec) * (size_t)r->caprec);
        r->pool = realloc(r->pool, sizeof(double) * rs * (size_t)r->caprec);
    }
    memcpy(r->pool, s->pool, sizeof(double) * rs * (size_t)s->nrec);
    for (int i = 0; i < s->nrec; i++) { r->recs[i] = s->recs[i]; r->recs[i].d = r->pool + rs * (size_t)i; }
    r->nrec = s->nrec;
    r->from = s->from;
    r->to = s->to;
}

void mc_planets_free(McPlanetSystem *s)
{
    if (!s) return;
    if (!s->reader) mc_ias_free(s->ias);
    free(s->recs);
    free(s->pool);
    free(s);
}

int mc_planets_n(const McPlanetSystem *s) { return s->n; }
McBodyId mc_planets_body(const McPlanetSystem *s, int k) { return s->ids[k]; }
const double *mc_planets_gm(const McPlanetSystem *s) { return s->gm; }
double mc_planets_jd0(const McPlanetSystem *s) { return s->jd0; }
double mc_planets_time(const McPlanetSystem *s) { return mc_ias_time(s->ias); }
double mc_planets_from(const McPlanetSystem *s) { return s->from; }
double mc_planets_to(const McPlanetSystem *s) { return s->to; }
long mc_planets_force_calls(const McPlanetSystem *s) { return s->ias->force_calls; }
int mc_planets_steps_stored(const McPlanetSystem *s) { return s->nrec; }

int mc_planets_index(const McPlanetSystem *s, McBodyId b)
{
    for (int k = 0; k < s->n; k++) if (s->ids[k] == b) return k;
    return -1;
}

void mc_planets_set_max_step(McPlanetSystem *s, double days)
{
    if (!(days > 0)) return;
    s->ias->max_dt = days;
    if (fabs(s->ias->dt) > days) s->ias->dt = s->ias->dt < 0 ? -days : days;
}

void mc_planets_new_stretch(McPlanetSystem *s)
{
    s->nrec = 0;
    s->from = s->to = mc_ias_time(s->ias);
}

static size_t rec_size(const McPlanetSystem *s) { return (size_t)s->n3 * 10; }

void mc_planets_advance(McPlanetSystem *s, double t_end, int max_steps)
{
    McIas15 *ias = s->ias;
    double dir = t_end >= mc_ias_time(ias) ? 1.0 : -1.0;
    if (ias->dt * dir < 0) ias->dt = -ias->dt;
    int k = 0;
    size_t rs = rec_size(s);
    while (((t_end - ias->t) - ias->t_lo) * dir > 1e-9 && k < max_steps) {
        mc_ias_step(ias, (t_end - ias->t) - ias->t_lo);
        if (s->nrec == s->caprec) {
            int cap = s->caprec ? s->caprec * 2 : 1024;
            double *pool = realloc(s->pool, sizeof(double) * rs * (size_t)cap);
            s->recs = realloc(s->recs, sizeof(Rec) * (size_t)cap);
            s->pool = pool;
            s->caprec = cap;
            for (int i = 0; i < s->nrec; i++) s->recs[i].d = s->pool + rs * (size_t)i;   /* el bloque se movió */
        }
        Rec *r = &s->recs[s->nrec];
        r->t0 = ias->last_t0; r->t0_lo = ias->last_t0_lo; r->dt = ias->last_dt;
        r->d = s->pool + rs * (size_t)s->nrec;
        size_t nb = sizeof(double) * (size_t)s->n3;
        memcpy(r->d, ias->x0, nb);
        memcpy(r->d + s->n3, ias->v0, nb);
        memcpy(r->d + 2 * s->n3, ias->a0, nb);
        for (int q = 0; q < 7; q++) memcpy(r->d + (3 + q) * s->n3, ias->b[q], nb);
        s->nrec++;
        k++;
    }
    s->to = mc_ias_time(ias);
}

/* El paso guardado que contiene t (búsqueda binaria; los pasos van en orden en cualquier dirección). */
static const Rec *rec_at(const McPlanetSystem *s, double t)
{
    int lo = 0, hi = s->nrec - 1;
    int fwd = s->recs[0].dt > 0;
    while (lo < hi) {
        int mid = (lo + hi + 1) / 2;
        const Rec *r = &s->recs[mid];
        if (fwd ? r->t0 <= t : r->t0 >= t) lo = mid; else hi = mid - 1;
    }
    return &s->recs[lo];
}

static void eval_dof(const McPlanetSystem *s, const Rec *r, double u, int j, double *x, double *v)
{
    int n3 = s->n3;
    double b[7];
    for (int q = 0; q < 7; q++) b[q] = r->d[(3 + q) * n3 + j];
    if (x) *x = mc_poly_x(r->d[j], r->d[n3 + j], r->d[2 * n3 + j], b, r->dt, u);
    if (v) *v = mc_poly_v(r->d[n3 + j], r->d[2 * n3 + j], b, r->dt, u);
}

void mc_planets_at(const McPlanetSystem *s, double t, double off, double *pos, double *vel, int sun_vel_only)
{
    if (s->nrec == 0) {
        memcpy(pos, s->ias->x, sizeof(double) * (size_t)s->n3);
        if (vel) memcpy(vel, s->ias->v, sizeof(double) * (size_t)s->n3);
        return;
    }
    const Rec *r = rec_at(s, t + off);
    double u = ((t - r->t0) + (off - r->t0_lo)) / r->dt;
    int nv = sun_vel_only ? 3 : s->n3;
    for (int j = 0; j < s->n3; j++) eval_dof(s, r, u, j, pos + j, vel && j < nv ? vel + j : NULL);
}

void mc_planets_body_at(const McPlanetSystem *s, double t, double off, int k, double *out, int with_vel)
{
    if (s->nrec == 0) {
        for (int c = 0; c < 3; c++) {
            out[c] = s->ias->x[3 * k + c];
            if (with_vel) out[3 + c] = s->ias->v[3 * k + c];
        }
        return;
    }
    const Rec *r = rec_at(s, t + off);
    double u = ((t - r->t0) + (off - r->t0_lo)) / r->dt;
    for (int c = 0; c < 3; c++) eval_dof(s, r, u, 3 * k + c, out + c, with_vel ? out + 3 + c : NULL);
}

void mc_planets_state(const McPlanetSystem *s, double *x, double *v)
{
    memcpy(x, s->ias->x, sizeof(double) * (size_t)s->n3);
    memcpy(v, s->ias->v, sizeof(double) * (size_t)s->n3);
}

void mc_planets_helio_state(const McPlanetSystem *s, int k, double out[6])
{
    for (int j = 0; j < 3; j++) {
        out[j] = s->ias->x[3 * k + j] - s->ias->x[j];
        out[3 + j] = s->ias->v[3 * k + j] - s->ias->v[j];
    }
}

double mc_planets_energy(const McPlanetSystem *s)
{
    const double *x = s->ias->x, *v = s->ias->v;
    double e = 0;
    for (int i = 0; i < s->n; i++) {
        e += 0.5 * s->gm[i] * (v[3 * i] * v[3 * i] + v[3 * i + 1] * v[3 * i + 1] + v[3 * i + 2] * v[3 * i + 2]);
        for (int k = i + 1; k < s->n; k++) {
            double dx = x[3 * k] - x[3 * i], dy = x[3 * k + 1] - x[3 * i + 1], dz = x[3 * k + 2] - x[3 * i + 2];
            e -= s->gm[i] * s->gm[k] / sqrt(dx * dx + dy * dy + dz * dz);
        }
    }
    return e;
}

double mc_planets_hill(const McPlanetSystem *s, int k, double r) { return r * cbrt(s->gm[k] / (3 * s->gm[0])); }
