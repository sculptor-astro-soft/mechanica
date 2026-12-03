/* Mechanica — partícula sin masa. Ver particle.h.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "particle.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

struct McParticle {
    int index;
    const McPlanetSystem *sys;
    int nb;
    const double *gms;
    double pos[3 * MC_NBODIES], vel[3 * MC_NBODIES];
    double t_start;
    int gr, need_vel, has_ng;
    McNonGrav ng;
    McEventRules rules;
    McIas15 *ias;
    double epsilon;

    McFate fate;
    McBodyId fate_body;
    double fate_jd;
    McEncounter *enc;
    int nenc;
    int enc_count[MC_NBODIES];
    McEncounter closest[MC_NBODIES];
    int has_closest[MC_NBODIES];

    /* muestras */
    double t_sample0, dt_sample;
    int n_samples, next_sample;
    McSampleSink sink;
    void *sink_ctx;
    double bin_q, bin_e;
    McOsc last_osc;

    /* por cuerpo: dentro de la zona del encuentro, el mínimo hasta ahora y la órbita al entrar */
    int in_zone[MC_NBODIES];
    double z_min[MC_NBODIES], z_jd[MC_NBODIES], z_v[MC_NBODIES], z_rel[MC_NBODIES][6];
    McOsc z_before[MC_NBODIES];
    int has_before[MC_NBODIES];
};

static McOsc helio_osc(const McParticle *p, const double x[3], const double v[3], const double *pos, const double *vel,
                       double h[6])
{
    for (int j = 0; j < 3; j++) { h[j] = x[j] - pos[j]; h[3 + j] = v[j] - vel[j]; }
    return mc_elements(p->gms[0], h);
}

static void accel(void *ctx, double t, double off, const double *x, const double *v, double *a)
{
    McParticle *p = ctx;
    mc_planets_at(p->sys, t, off, p->pos, p->need_vel ? p->vel : NULL, 1);
    double ax = 0, ay = 0, az = 0;
    for (int k = 0; k < p->nb; k++) {
        double dx = x[0] - p->pos[3 * k], dy = x[1] - p->pos[3 * k + 1], dz = x[2] - p->pos[3 * k + 2];
        double r2 = dx * dx + dy * dy + dz * dz;
        double f = p->gms[k] / (r2 * sqrt(r2));
        ax -= f * dx; ay -= f * dy; az -= f * dz;
    }
    a[0] = ax; a[1] = ay; a[2] = az;
    if (p->need_vel) {
        double r[3] = { x[0] - p->pos[0], x[1] - p->pos[1], x[2] - p->pos[2] };
        double u[3] = { v[0] - p->vel[0], v[1] - p->vel[1], v[2] - p->vel[2] };
        if (p->gr) mc_force_relativity(p->gms[0], r, u, a);
        if (p->has_ng && (isnan(p->ng.until_days) || fabs((t - p->t_start) + off) <= p->ng.until_days))
            mc_force_nongrav(&p->ng, r, u, a);
    }
}

static void emit(McParticle *p, int k, double jd, const double h[6], const McOsc *o)
{
    if (!p->sink) return;
    McSample s;
    s.index = k; s.jd = jd;
    memcpy(s.helio, h, sizeof s.helio);
    s.osc = *o;
    s.q_min = fmin(p->bin_q, o->q);
    s.e_max = fmax(p->bin_e, o->e);
    p->bin_q = INFINITY; p->bin_e = 0;
    p->sink(p->sink_ctx, p->index, &s);
}

McParticle *mc_particle_new(int index, double t0, const double state[6], const McNonGrav *ng, int gr,
                            const McPlanetSystem *sys, McEventRules rules, double t_sample0, double dt_sample,
                            int n_samples, McSampleSink sink, void *sink_ctx, double epsilon)
{
    McParticle *p = calloc(1, sizeof *p);
    p->index = index;
    p->sys = sys;
    p->nb = mc_planets_n(sys);
    p->gms = mc_planets_gm(sys);
    p->t_start = t0;
    p->gr = gr;
    p->has_ng = mc_nongrav_active(ng);
    if (p->has_ng) p->ng = *ng;
    p->need_vel = gr || p->has_ng;
    p->rules = rules;
    p->epsilon = epsilon;
    p->ias = mc_ias_new(3, accel, p, epsilon);
    p->ias->min_dt = 1e-7;
    p->t_sample0 = t_sample0; p->dt_sample = dt_sample; p->n_samples = n_samples;
    p->sink = sink; p->sink_ctx = sink_ctx;
    p->bin_q = INFINITY;
    for (int k = 0; k < MC_NBODIES; k++) p->z_min[k] = INFINITY;
    mc_ias_init(p->ias, t0, state, state + 3, 1.0);
    mc_planets_at(sys, t0, 0, p->pos, p->vel, 0);
    double h[6];
    p->last_osc = helio_osc(p, state, state + 3, p->pos, p->vel, h);
    /* un primer paso desde la órbita: 1/100 de la escala de tiempo del perihelio, a lo sumo 10 días */
    double tq = mc_period(p->gms[0], p->last_osc.q);
    p->ias->dt = fmin(10.0, fmax(1e-3, tq / 100));
    if (n_samples > 0 && fabs(t0 - t_sample0) < 1e-9) {
        emit(p, 0, mc_planets_jd0(sys) + t0, h, &p->last_osc);
        p->next_sample = 1;
    }
    return p;
}

void mc_particle_free(McParticle *p)
{
    if (!p) return;
    mc_ias_free(p->ias);
    free(p->enc);
    free(p);
}

static double jd_at(const McParticle *p, double u)
{
    return mc_planets_jd0(p->sys) + p->ias->last_t0 + (p->ias->last_t0_lo + u * p->ias->last_dt);
}

static double body_distance(McParticle *p, int k, double u)
{
    double bk[3];
    mc_planets_body_at(p->sys, p->ias->last_t0, p->ias->last_t0_lo + u * p->ias->last_dt, k, bk, 0);
    double d2 = 0;
    for (int j = 0; j < 3; j++) { double d = mc_ias_dense_x(p->ias, u, j) - bk[j]; d2 += d * d; }
    return sqrt(d2);
}

static void rel_state(McParticle *p, int k, double u, double out[6])
{
    double bk[6];
    mc_planets_body_at(p->sys, p->ias->last_t0, p->ias->last_t0_lo + u * p->ias->last_dt, k, bk, 1);
    for (int j = 0; j < 3; j++) {
        out[j] = mc_ias_dense_x(p->ias, u, j) - bk[j];
        out[3 + j] = mc_ias_dense_v(p->ias, u, j) - bk[3 + j];
    }
}

/* La distancia mínima al cuerpo k en el último paso: muestreada en los nodos de Radau y, si cae dentro del paso,
 * refinada por sección áurea. Devuelve la distancia y deja la fracción del paso en *u_min. */
static double minimum(McParticle *p, int k, double *u_min)
{
    static const double nodes[9] = { 0.0, 0.0563, 0.1802, 0.3526, 0.5472, 0.7342, 0.8853, 0.9775, 1.0 };
    double nd[9];
    int best = 0;
    for (int j = 0; j < 9; j++) { nd[j] = body_distance(p, k, nodes[j]); if (nd[j] < nd[best]) best = j; }
    if (best == 0 || best == 8) { *u_min = nodes[best]; return nd[best]; }
    double lo = nodes[best - 1], hi = nodes[best + 1], phi = 0.6180339887498949;
    double c = hi - phi * (hi - lo), e = lo + phi * (hi - lo);
    double fc = body_distance(p, k, c), fe = body_distance(p, k, e);
    for (int it = 0; it < 30; it++) {
        if (fc < fe) { hi = e; e = c; fe = fc; c = hi - phi * (hi - lo); fc = body_distance(p, k, c); }
        else { lo = c; c = e; fc = fe; e = lo + phi * (hi - lo); fe = body_distance(p, k, e); }
    }
    double u = (lo + hi) / 2, dm = body_distance(p, k, u);
    if (dm < nd[best]) { *u_min = u; return dm; }
    *u_min = nodes[best];
    return nd[best];
}

static double zone(McParticle *p, int k)
{
    McBodyId b = mc_planets_body(p->sys, k);
    if (b == MC_MOON) {
        int e = mc_planets_index(p->sys, MC_EARTH);
        double dx = p->pos[3 * k] - p->pos[3 * e], dy = p->pos[3 * k + 1] - p->pos[3 * e + 1],
               dz = p->pos[3 * k + 2] - p->pos[3 * e + 2];
        return p->rules.hill_factor * sqrt(dx * dx + dy * dy + dz * dz) * cbrt(p->gms[k] / (3 * p->gms[e]));
    }
    double dx = p->pos[3 * k] - p->pos[0], dy = p->pos[3 * k + 1] - p->pos[1], dz = p->pos[3 * k + 2] - p->pos[2];
    return p->rules.hill_factor * mc_planets_hill(p->sys, k, sqrt(dx * dx + dy * dy + dz * dz));
}

static void close_zone(McParticle *p, int k, const McOsc *osc)
{
    const McOsc *before = p->has_before[k] ? &p->z_before[k] : osc;
    McEncounter e = { mc_planets_body(p->sys, k), p->z_jd[k], p->z_min[k], p->z_v[k],
                      before->a, before->e, before->q, before->i, osc->a, osc->e, osc->q, osc->i, { 0 } };
    memcpy(e.rel, p->z_rel[k], sizeof e.rel);
    p->enc_count[k]++;
    if (p->nenc < p->rules.max_records) {
        if (!(p->nenc & (p->nenc - 1)) || p->nenc == 0)
            p->enc = realloc(p->enc, sizeof(McEncounter) * (size_t)(p->nenc ? 2 * p->nenc : 4));
        p->enc[p->nenc++] = e;
    }
    if (!p->has_closest[k] || e.d_min < p->closest[k].d_min) { p->closest[k] = e; p->has_closest[k] = 1; }
    p->in_zone[k] = 0; p->z_min[k] = INFINITY; p->has_before[k] = 0;
}

static void end(McParticle *p, McFate f, McBodyId b, double jd) { p->fate = f; p->fate_body = b; p->fate_jd = jd; }

/* Lleva la cuenta del encuentro con el cuerpo k en el paso recién dado; 1 si la partícula lo chocó. */
static int check_body(McParticle *p, int k, const McOsc *prev, const McOsc *osc)
{
    const double *x = p->ias->x, *v = p->ias->v;
    double dx = x[0] - p->pos[3 * k], dy = x[1] - p->pos[3 * k + 1], dz = x[2] - p->pos[3 * k + 2];
    double d1 = sqrt(dx * dx + dy * dy + dz * dz);
    double zn = zone(p, k);
    /* descarte rápido: ni en línea recta a la velocidad relativa pudo haberse acercado */
    double ux = v[0] - p->vel[3 * k], uy = v[1] - p->vel[3 * k + 1], uz = v[2] - p->vel[3 * k + 2];
    double reach = sqrt(ux * ux + uy * uy + uz * uz) * fabs(p->ias->last_dt);
    if (!p->in_zone[k] && d1 - reach > 1.5 * zn) return 0;
    double u;
    double dm = minimum(p, k, &u);
    if (dm < p->z_min[k] && (p->in_zone[k] || dm < zn)) {
        p->z_min[k] = dm;
        p->z_jd[k] = jd_at(p, u);
        rel_state(p, k, u, p->z_rel[k]);
        const double *r = p->z_rel[k];
        p->z_v[k] = sqrt(r[3] * r[3] + r[4] * r[4] + r[5] * r[5]) * MC_AU_KM / MC_DAY_S;
    }
    if (!p->in_zone[k] && dm < zn) { p->in_zone[k] = 1; p->z_before[k] = *prev; p->has_before[k] = 1; }
    McBodyId b = mc_planets_body(p->sys, k);
    if (p->in_zone[k] && p->z_min[k] < MC_BODIES[b].radius_km / MC_AU_KM) {
        double jd = p->z_jd[k];
        close_zone(p, k, osc);
        end(p, MC_FATE_PLANET, b, jd);
        return 1;
    }
    if (p->in_zone[k] && d1 > zn) close_zone(p, k, osc);
    return 0;
}

/* Las muestras cuyos tiempos caen dentro del último paso. */
static void write_samples(McParticle *p)
{
    double jd0 = mc_planets_jd0(p->sys);
    while (p->next_sample < p->n_samples) {
        double ts = p->t_sample0 + p->next_sample * p->dt_sample;
        double u = mc_ias_fraction(p->ias, ts, 0);
        if (u > 1.0 + 1e-9) break;   /* la última muestra puede caer un redondeo después del final */
        double h[6];
        McOsc o;
        if (fabs(u - 1.0) < 1e-9) {
            double x[3] = { p->ias->x[0], p->ias->x[1], p->ias->x[2] }, v[3] = { p->ias->v[0], p->ias->v[1], p->ias->v[2] };
            o = helio_osc(p, x, v, p->pos, p->vel, h);
        } else {
            double ps[3 * MC_NBODIES], vs[3 * MC_NBODIES];
            mc_planets_at(p->sys, p->ias->last_t0, p->ias->last_t0_lo + u * p->ias->last_dt, ps, vs, 1);
            double x[3], v[3];
            for (int j = 0; j < 3; j++) { x[j] = mc_ias_dense_x(p->ias, u, j); v[j] = mc_ias_dense_v(p->ias, u, j); }
            o = helio_osc(p, x, v, ps, vs, h);
        }
        emit(p, p->next_sample, jd0 + ts, h, &o);
        p->next_sample++;
    }
}

void mc_particle_set_max_step(McParticle *p, double days)
{
    if (!(days > 0)) return;
    p->ias->max_dt = days;
    if (fabs(p->ias->dt) > days) p->ias->dt = p->ias->dt < 0 ? -days : days;
}

void mc_particle_advance_to(McParticle *p, double t_end)
{
    if (p->fate != MC_ACTIVE) return;
    double sun_r = MC_BODIES[MC_SUN].radius_km / MC_AU_KM;
    McIas15 *ias = p->ias;
    double dir = t_end >= mc_ias_time(ias) ? 1.0 : -1.0;
    while (((t_end - ias->t) - ias->t_lo) * dir > 1e-9 && p->fate == MC_ACTIVE) {
        McOsc prev = p->last_osc;
        mc_ias_step(ias, (t_end - ias->t) - ias->t_lo);
        mc_planets_at(p->sys, ias->t, ias->t_lo, p->pos, p->vel, 0);
        double h[6];
        double x[3] = { ias->x[0], ias->x[1], ias->x[2] }, v[3] = { ias->v[0], ias->v[1], ias->v[2] };
        McOsc osc = helio_osc(p, x, v, p->pos, p->vel, h);
        p->last_osc = osc;
        if (osc.q < p->bin_q) p->bin_q = osc.q;
        if (osc.e > p->bin_e) p->bin_e = osc.e;
        double rh = sqrt(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]);
        /* el Sol: solo si el perihelio osculador está por debajo de su superficie */
        if (osc.q < sun_r * 1.5) {
            double u, dm = minimum(p, 0, &u);
            if (dm < sun_r) { end(p, MC_FATE_SUN, MC_SUN, jd_at(p, u)); break; }
        }
        for (int k = 1; k < p->nb; k++) if (check_body(p, k, &prev, &osc)) break;
        if (p->fate != MC_ACTIVE) break;
        if (rh > p->rules.r_max) { end(p, MC_FATE_EJECTED, MC_SUN, jd_at(p, 1.0)); break; }
        write_samples(p);
    }
}

McFate mc_particle_fate(const McParticle *p) { return p->fate; }
McBodyId mc_particle_fate_body(const McParticle *p) { return p->fate_body; }
double mc_particle_fate_jd(const McParticle *p) { return p->fate_jd; }
double mc_particle_time(const McParticle *p) { return mc_ias_time(p->ias); }
long mc_particle_force_calls(const McParticle *p) { return p->ias->force_calls; }
int mc_particle_samples_written(const McParticle *p) { return p->next_sample; }

void mc_particle_state(const McParticle *p, double out[6])
{
    for (int j = 0; j < 3; j++) { out[j] = p->ias->x[j]; out[3 + j] = p->ias->v[j]; }
}

int mc_particle_encounters(const McParticle *p, const McEncounter **list) { *list = p->enc; return p->nenc; }
int mc_particle_encounter_count(const McParticle *p, int k) { return p->enc_count[k]; }
const McEncounter *mc_particle_closest(const McParticle *p, int k) { return p->has_closest[k] ? &p->closest[k] : NULL; }
