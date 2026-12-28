/* Mechanica — pruebas del núcleo (sin GTK): make test.
 * Las pruebas de Orbit Lab (engine/src/test) se van sumando a medida que se porta el motor.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "../core/consts.h"
#include "../core/ephem.h"
#include "../core/ias15.h"
#include "../core/kepler.h"
#include "../core/orbit.h"
#include "../core/particle.h"
#include "../core/planets.h"
#include "../core/resonance.h"
#include "../core/run.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../core/sas_compat.h"

static int fails, checks;

static void near(const char *what, double got, double want, double tol)
{
    checks++;
    if (!(fabs(got - want) <= tol)) {
        fails++;
        printf("FALLA %s: %.15g (se esperaba %.15g ± %g)\n", what, got, want, tol);
    }
}

/* Elementos → estado → elementos, para elipses e hipérbolas (EngineTest.elementsRoundTrip). */
static void elements_round_trip(void)
{
    double gm = MC_GM_SUN;
    double cases[][2] = { { 0.0167, 0.983 }, { 0.5, 1.0 }, { 0.967, 0.586 }, { 1.2, 0.25 }, { 3.0, 1.4 } };
    for (int k = 0; k < 5; k++) {
        double e = cases[k][0], q = cases[k][1], s[6];
        char w[64];
        mc_state_from_cometary(gm, q, e, 0.4, 1.1, 2.2, 0.0, 321.0, s);
        McOsc o = mc_elements(gm, s);
        snprintf(w, sizeof w, "q (e=%g)", e); near(w, o.q, q, 1e-12);
        snprintf(w, sizeof w, "e (e=%g)", e); near(w, o.e, e, 1e-12);
        snprintf(w, sizeof w, "i (e=%g)", e); near(w, o.i, 0.4, 1e-12);
        snprintf(w, sizeof w, "nodo (e=%g)", e); near(w, o.node, 1.1, 1e-11);
        snprintf(w, sizeof w, "peri (e=%g)", e); near(w, o.peri, 2.2, 1e-10);
    }
    /* la anomalía media vuelve igual */
    double s[6];
    mc_state_from_elements(gm, 2.5, 0.3, 0.2, 0.7, 1.9, 4.0, s);
    McOsc o = mc_elements(gm, s);
    near("a (clásicos)", o.a, 2.5, 1e-12);
    near("M (clásicos)", o.m, 4.0, 1e-10);
    printf("ELEM ida y vuelta: ok\n");
}

/* Kepler con e alta y M cerca de 0 y de π. */
static void kepler_equation(void)
{
    double es[] = { 0.0, 0.1, 0.5, 0.9, 0.99, 0.999 };
    double ms[] = { -3.1, -1e-6, 1e-6, 0.05, 1.0, 3.14159, 10.0 };
    for (int i = 0; i < 6; i++)
        for (int j = 0; j < 7; j++) {
            double E = mc_eccentric(ms[j], es[i]);
            near("E − e sin E = M", E - es[i] * sin(E), ms[j], 1e-12);
        }
    double H = mc_hyperbolic(5.0, 1.5);
    near("e sinh H − H = M", 1.5 * sinh(H) - H, 5.0, 1e-12);
    printf("KEPLER: ok\n");
}

/* Tisserand: un cometa de la familia de Júpiter (67P) da 2 < T_J < 3; la órbita de Júpiter misma da 3. */
static void tisserand(void)
{
    near("T_J de Júpiter", mc_tisserand(5.2026, 0.0, 0.0, 5.2026), 3.0, 1e-12);
    double t67p = mc_tisserand(3.46, 0.64, 7.04 * MC_DEG, 5.2026);
    checks++;
    if (!(t67p > 2.6 && t67p < 2.9)) { fails++; printf("FALLA T_J de 67P: %g\n", t67p); }
    near("período de 1 au", mc_period(MC_GM_SUN, 1.0), 365.2569, 2e-3);
    printf("TISSERAND: ok\n");
}

/* ------------------------------------------------------------------ motor (EngineTest.kt, ProblemTest.kt) */

#define JD0 2461000.5

static void kepler_force(void *ctx, double t, double off, const double *x, const double *v, double *a)
{
    (void)ctx; (void)t; (void)off; (void)v;
    double r = sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]), f = -MC_GM_SUN / (r * r * r);
    a[0] = f * x[0]; a[1] = f * x[1]; a[2] = f * x[2];
}

/* IAS15 en una órbita de e = 0.9 durante 20 períodos, y la vuelta al comienzo. */
static void ias15_two_body(void)
{
    double s0[6];
    mc_state_from_elements(MC_GM_SUN, 1.0, 0.9, 0.3, 1.0, 2.0, 0.5, s0);
    McIas15 *ias = mc_ias_new(3, kepler_force, NULL, 1e-9);
    mc_ias_init(ias, 0, s0, s0 + 3, 1.0);
    double t_end = 20 * mc_period(MC_GM_SUN, 1.0);
    while (t_end - mc_ias_time(ias) > 1e-9) mc_ias_step(ias, t_end - mc_ias_time(ias));
    double s[6] = { ias->x[0], ias->x[1], ias->x[2], ias->v[0], ias->v[1], ias->v[2] };
    McOsc o = mc_elements(MC_GM_SUN, s);
    double dm = mc_norm(o.m - 0.5 + MC_PI) - MC_PI;
    printf("IAS15 2 cuerpos e=0.9, 20 vueltas: %ld pasos, Δa=%.2e ΔM=%.2e\n", ias->steps, o.a - 1, dm);
    near("IAS15 a", o.a, 1.0, 1e-11);
    near("IAS15 M", dm, 0.0, 1e-9);
    while (mc_ias_time(ias) > 1e-9) mc_ias_step(ias, -mc_ias_time(ias));
    double d = sqrt(pow(ias->x[0] - s0[0], 2) + pow(ias->x[1] - s0[1], 2) + pow(ias->x[2] - s0[2], 2));
    near("IAS15 vuelta al comienzo (au)", d, 0, 1e-9);
    mc_ias_free(ias);
}

/* Un sobrevuelo a 2.6e-4 au de la Tierra (Apophis en 2029), con la Tierra a 1 au del origen: las posiciones llevan el
 * redondeo de 1 au. Con el criterio original de IAS15 (|b₇| sobre |a|) el error estimado no bajaba al achicar el paso y
 * se iba al mínimo: 385 000 pasos. Con el de Pham, Rein & Spiegel (2024), un centenar, y el mismo resultado que con
 * una tolerancia mil veces más fina. */
static void flyby_force(void *ctx, double t, double off, const double *x, const double *v, double *a)
{
    (void)ctx; (void)v;
    double T = t + off, gme = 8.887692445125634e-10;
    double dx = x[0] - 1.0, dy = x[1] - 0.0172 * T, dz = x[2], r2 = dx * dx + dy * dy + dz * dz, k = gme / (r2 * sqrt(r2));
    double R = sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]), ks = MC_GM_SUN / (R * R * R);
    a[0] = -k * dx - ks * x[0]; a[1] = -k * dy - ks * x[1]; a[2] = -k * dz - ks * x[2];
}

static void ias15_close_flyby(void)
{
    double vrel = 7.0 / MC_AU_KM * 86400, b = 2.6e-4, out[2][3];
    long steps[2];
    for (int pass = 0; pass < 2; pass++) {
        double x[3] = { 1.0 + b, -vrel - 0.0172, 0 }, v[3] = { 0, 0.0172 + vrel, 0 };
        McIas15 *s = mc_ias_new(3, flyby_force, NULL, pass ? 1e-12 : 1e-9);
        s->max_dt = 1.366;
        s->min_dt = 1e-7;
        mc_ias_init(s, -1.0, x, v, 0.01);
        while (1.0 - mc_ias_time(s) > 1e-12) mc_ias_step(s, 1.0 - mc_ias_time(s));
        for (int j = 0; j < 3; j++) out[pass][j] = s->x[j];
        steps[pass] = s->steps;
        mc_ias_free(s);
    }
    double d = sqrt(pow(out[0][0] - out[1][0], 2) + pow(out[0][1] - out[1][1], 2) + pow(out[0][2] - out[1][2], 2));
    printf("IAS15 sobrevuelo a 2.6e-4 au de la Tierra: %ld pasos (%ld con ε = 1e-12), Δx=%.1e au\n", steps[0], steps[1], d);
    near("IAS15 sobrevuelo: pasos", steps[0] < 1000 ? 0 : (double)steps[0], 0, 0.5);
    near("IAS15 sobrevuelo: posición (au)", d, 0, 1e-10);
}

static void planets_energy(void)
{
    McPerturbers p = { MC_ALL_PLANETS, 0, 0 };
    McPlanetSystem *s = mc_planets_new(&p, JD0, 0, 1e-9, NULL, 0);
    double e0 = mc_planets_energy(s);
    mc_planets_advance(s, 100 * MC_YEAR_D, 10000000);
    double de = fabs((mc_planets_energy(s) - e0) / e0);
    printf("PLANETAS 100 años: dE/E=%.2e, %d pasos\n", de, mc_planets_steps_stored(s));
    near("energía de los planetas", de, 0, 1e-12);
    mc_planets_free(s);
}

/* Marte como partícula sin masa con los otros planetas tiene que seguir al Marte de VSOP87. */
static void mars_as_particle(void)
{
    double span = 50 * MC_YEAR_D;
    McPerturbers p = { MC_ALL_PLANETS & ~(1u << MC_MARS), 0, 0 };
    McPlanetSystem *s = mc_planets_new(&p, JD0, 1, 1e-9, NULL, 0);
    double ms[6], px[3 * MC_NBODIES], pv[3 * MC_NBODIES], b[6];
    mc_ephem_helio_state(MC_MARS, JD0, ms);
    mc_planets_state(s, px, pv);
    for (int j = 0; j < 3; j++) { b[j] = ms[j] + px[j]; b[3 + j] = ms[3 + j] + pv[j]; }
    McParticle *m = mc_particle_new(0, 0, b, NULL, 1, s, MC_RULES_DEFAULT, 0, span / 10, 11, NULL, NULL, 1e-9);
    double t = 0;
    while (t < span - 1e-9) {
        double te = fmin(span, t + 3650.0);
        mc_planets_new_stretch(s);
        mc_planets_advance(s, te, 1000000);
        mc_particle_advance_to(m, te);
        t = te;
    }
    mc_planets_state(s, px, pv);
    mc_particle_state(m, b);
    double want[3];
    mc_ephem_helio_pos(MC_MARS, JD0 + span, want);
    double d = 0;
    for (int j = 0; j < 3; j++) d += pow(b[j] - px[j] - want[j], 2);
    d = sqrt(d) * MC_AU_KM;
    printf("MARTE como partícula, 50 años: a %.0f km de VSOP87; %d muestras\n", d, mc_particle_samples_written(m));
    checks++;
    if (!(d < 60000)) { fails++; printf("FALLA Marte: %.0f km\n", d); }
    near("muestras de Marte", mc_particle_samples_written(m), 11, 0);
    mc_particle_free(m);
    mc_planets_free(s);
}

static McOrbit test_orbit(void)
{
    McOrbit o;
    memset(&o, 0, sizeof o);
    o.epoch = JD0; o.e = 0.19; o.q = 0.746; o.tp = JD0 + 50; o.node = 204; o.peri = 126; o.i = 3.34;
    return o;
}

static void clones_covariance(void)
{
    double sig[6] = { 1e-7, 2e-8, 1e-3, 1e-5, 2e-5, 1e-6 }, corr = 0.8;
    McOrbit o = test_orbit();
    const char *lb[6] = { "e", "q", "tp", "node", "peri", "i" };
    o.ncov = 6;
    for (int i = 0; i < 6; i++) {
        snprintf(o.cov_labels[i], sizeof o.cov_labels[i], "%s", lb[i]);
        for (int j = 0; j < 6; j++)
            o.cov[i][j] = i == j ? sig[i] * sig[i] : (i + j == 1 ? corr * sig[0] * sig[1] : 0);
    }
    int n = 4000;
    McOrbit *cl = malloc(sizeof(McOrbit) * (size_t)n);
    mc_clones_make(&o, n, MC_CLONES_RANDOM, 7, 3.0, cl);
    double se = 0, sq = 0, sx = 0;
    for (int k = 0; k < n; k++) {
        double de = cl[k].e - o.e, dq = cl[k].q - o.q;
        se += de * de; sq += dq * dq; sx += de * dq;
    }
    double sde = sqrt(se / n), sdq = sqrt(sq / n), r = sx / n / (sde * sdq);
    printf("CLONES σe=%.3f σq=%.3f r=%.3f\n", sde / sig[0], sdq / sig[1], r);
    near("clones σe", sde / sig[0], 1, 0.05);
    near("clones σq", sdq / sig[1], 1, 0.05);
    near("clones correlación", r, corr, 0.03);
    mc_clones_make(&o, 11, MC_CLONES_LOV, 0, 3.0, cl);
    near("LOV: el del medio es el nominal", cl[5].e, o.e, 1e-15);
    near("LOV simétrico", -(cl[0].e - o.e), cl[10].e - o.e, 1e-15);
    free(cl);
}

/* Constante de Jacobi en el sistema rotante, desde estados baricéntricos del Sol, el planeta y la partícula. */
static double jacobi(const double *sun, const double *pl, const double *p, double gs, double gp)
{
    double r[3], v[3];
    for (int j = 0; j < 3; j++) { r[j] = pl[j] - sun[j]; v[j] = pl[3 + j] - sun[3 + j]; }
    double h[3] = { r[1] * v[2] - r[2] * v[1], r[2] * v[0] - r[0] * v[2], r[0] * v[1] - r[1] * v[0] };
    double r2 = r[0] * r[0] + r[1] * r[1] + r[2] * r[2];
    double w[3] = { h[0] / r2, h[1] / r2, h[2] / r2 };
    double u[3] = { p[3] - (w[1] * p[2] - w[2] * p[1]), p[4] - (w[2] * p[0] - w[0] * p[2]), p[5] - (w[0] * p[1] - w[1] * p[0]) };
    double w2 = w[0] * w[0] + w[1] * w[1] + w[2] * w[2], rw = p[0] * w[0] + p[1] * w[1] + p[2] * w[2];
    double cent = w2 * (p[0] * p[0] + p[1] * p[1] + p[2] * p[2]) - rw * rw;
    double d1 = sqrt(pow(p[0] - sun[0], 2) + pow(p[1] - sun[1], 2) + pow(p[2] - sun[2], 2));
    double d2 = sqrt(pow(p[0] - pl[0], 2) + pow(p[1] - pl[1], 2) + pow(p[2] - pl[2], 2));
    return cent + 2 * (gs / d1 + gp / d2) - (u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
}

static void restricted_jacobi(void)
{
    McPerturbers p = { 1u << MC_JUPITER, 0, 1 };
    McPlanetSystem *s = mc_planets_new(&p, JD0, 0, 1e-9, NULL, 1);
    McOrbit hilda = test_orbit();
    hilda.e = 0.14; hilda.q = 3.97 * 0.86; hilda.tp = JD0 - 200; hilda.node = 228; hilda.peri = 39; hilda.i = 7.8;
    double h[6], b[6], x[6], v[6];
    mc_orbit_helio_state(&hilda, h);
    mc_planets_state(s, x, v);
    for (int j = 0; j < 3; j++) { b[j] = h[j] + x[j]; b[3 + j] = h[3 + j] + v[j]; }
    McParticle *m = mc_particle_new(0, 0, b, NULL, 0, s, MC_RULES_DEFAULT, 0, 1e12, 0, NULL, NULL, 1e-9);
    const double *gm = mc_planets_gm(s);
    double c0, c1;
    {
        double sun[6] = { x[0], x[1], x[2], v[0], v[1], v[2] }, pl[6] = { x[3], x[4], x[5], v[3], v[4], v[5] }, ps[6];
        mc_particle_state(m, ps);
        c0 = jacobi(sun, pl, ps, gm[0], gm[1]);
    }
    double span = 500 * MC_YEAR_D, t = 0;
    while (t < span - 1e-9) {
        double te = fmin(span, t + 3650.0);
        mc_planets_new_stretch(s);
        mc_planets_advance(s, te, 1000000);
        mc_particle_advance_to(m, te);
        t = te;
    }
    mc_planets_state(s, x, v);
    {
        double sun[6] = { x[0], x[1], x[2], v[0], v[1], v[2] }, pl[6] = { x[3], x[4], x[5], v[3], v[4], v[5] }, ps[6];
        mc_particle_state(m, ps);
        c1 = jacobi(sun, pl, ps, gm[0], gm[1]);
    }
    double ph[6];
    mc_planets_helio_state(s, 1, ph);
    McOsc po = mc_elements(gm[0] + gm[1], ph);
    printf("RESTRINGIDO 500 años: dC/C=%.2e, e del planeta=%.1e\n", (c1 - c0) / c0, po.e);
    near("Jacobi", (c1 - c0) / c0, 0, 1e-9);
    near("planeta circular", po.e, 0, 1e-9);
    mc_particle_free(m);
    mc_planets_free(s);
}

/* Lee la columna col (desde 0) de un CSV de muestras; devuelve cuántas filas. */
static int read_col(const char *path, int col, double *out, int max)
{
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[4096];
    int n = 0;
    while (fgets(line, sizeof line, f) && n < max) {
        if (line[0] == '#' || line[0] == 'j') continue;
        char *p = line;
        for (int k = 0; k < col && p; k++) { p = strchr(p, ','); if (p) p++; }
        if (p) out[n++] = strtod(p, NULL);
    }
    fclose(f);
    return n;
}

static char tmpdir[256];

static const char *mkdir_tmp(const char *name)
{
    static char d[512];
    snprintf(d, sizeof d, "%s/%s", tmpdir, name);
    mkdir(d, 0755);
    return d;
}

static long file_size(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 ? (long)st.st_size : -1;
}

/* El problema de 2 cuerpos es Kepler: a y e constantes en todas las muestras. */
static void two_body_run(void)
{
    McRunConfig c;
    mc_run_config_default(&c);
    c.problem = MC_PROBLEM_TWO;
    c.gr = 0;
    c.years = 1234;                     /* en 2 cuerpos no cuenta: se integra un período */
    c.out.interval_days = NAN;          /* unas 1000 muestras de la vuelta (cada paso) */
    c.out.fields = MC_OUT_ASTEROIDAL | MC_OUT_CARTESIAN;
    c.nobjects = 1;
    c.objects = calloc(1, sizeof(McObjectSpec));
    snprintf(c.objects[0].name, sizeof c.objects[0].name, "prueba");
    c.objects[0].orbit = test_orbit();
    c.objects[0].orbit.e = 0.5; c.objects[0].orbit.q = 1.0; c.objects[0].orbit.tp = JD0 + 100;
    c.objects[0].orbit.node = 30; c.objects[0].orbit.peri = 60; c.objects[0].orbit.i = 10;
    char err[256];
    const char *d = mkdir_tmp("dos");
    int rc = mc_run(&c, d, NULL, NULL, NULL, err, sizeof err);
    char p[1200];
    snprintf(p, sizeof p, "%s/p0000.csv", d);
    double a[1200] = { 0 }, e[1200] = { 0 }, jd[1200] = { 0 };
    int na = read_col(p, 1, a, 1200), ne = read_col(p, 2, e, 1200);
    read_col(p, 0, jd, 1200);
    double da = 0, de = 0;
    for (int k = 0; k < na; k++) da = fmax(da, fabs(a[k] - 2.0));
    for (int k = 0; k < ne; k++) de = fmax(de, fabs(e[k] - 0.5));
    printf("DOS CUERPOS 2 vueltas: %d muestras, max|Δa|=%.1e max|Δe|=%.1e\n", na, da, de);
    near("corrida de 2 cuerpos", rc, 0, 0);
    near("muestras de 2 cuerpos", na, 1001, 0);
    near("2 cuerpos: un período", jd[na - 1] - jd[0], mc_period(MC_GM_SUN, 2.0), 1e-6);
    near("2 cuerpos a", da, 0, 1e-9);
    near("2 cuerpos e", de, 0, 1e-9);
    mc_run_config_free(&c);
}

/* Integración previa: una órbita dada en jd0 y la corrida empezando 1000 días después tiene que dar lo mismo que
 * la corrida desde jd0 en ese momento. Y la estimación del espacio contra lo escrito. */
static void common_epoch_and_size(void)
{
    McRunConfig c;
    mc_run_config_default(&c);
    c.perturbers.planets = MC_ALL_PLANETS & ~(1u << MC_MERCURY);
    c.years = 1000.0 / MC_YEAR_D * 2;
    c.out.interval_days = 1000;
    c.out.fields = MC_OUT_ASTEROIDAL;
    c.out.planets = 1;
    c.nobjects = 1;
    c.objects = calloc(1, sizeof(McObjectSpec));
    snprintf(c.objects[0].name, sizeof c.objects[0].name, "NEA");
    c.objects[0].orbit = test_orbit();
    char err[256], p[600];
    const char *d1 = mkdir_tmp("desde");
    mc_run(&c, d1, NULL, NULL, NULL, err, sizeof err);
    double a1[8], e1[8];
    snprintf(p, sizeof p, "%s/p0000.csv", d1);
    read_col(p, 1, a1, 8);
    read_col(p, 2, e1, 8);
    c.start = JD0 + 1000;
    c.years = 1000.0 / MC_YEAR_D;
    const char *d2 = mkdir_tmp("despues");
    mc_run(&c, d2, NULL, NULL, NULL, err, sizeof err);
    double a2[8], e2[8];
    snprintf(p, sizeof p, "%s/p0000.csv", d2);
    read_col(p, 1, a2, 8);
    read_col(p, 2, e2, 8);
    printf("ÉPOCA COMÚN: Δa=%.1e Δe=%.1e\n", a2[0] - a1[1], e2[0] - e1[1]);
    near("época común a", a2[0], a1[1], 1e-10);
    near("época común e", e2[0], e1[1], 1e-10);
    mc_run_config_free(&c);

    /* espacio: 3 objetos con 20 clones, 2000 muestras */
    mc_run_config_default(&c);
    c.perturbers.planets = (1u << MC_JUPITER) | (1u << MC_SATURN);
    c.years = 400;
    c.out.interval_days = 400 * MC_YEAR_D / 1199;   /* 122 días: más que el paso (Júpiter / 40) */
    c.out.fields = MC_OUT_ASTEROIDAL | MC_OUT_COMETARY | MC_OUT_CARTESIAN | MC_OUT_EXTREMES | MC_OUT_TISSERAND;
    c.nobjects = 3;
    c.objects = calloc(3, sizeof(McObjectSpec));
    for (int k = 0; k < 3; k++) {
        McOrbit *o = &c.objects[k].orbit;
        *o = test_orbit();
        o->q = 3.0 + k; o->e = 0.1;
        o->ncov = 6;
        const char *lb[6] = { "e", "q", "tp", "node", "peri", "i" };
        for (int i = 0; i < 6; i++) { snprintf(o->cov_labels[i], 8, "%s", lb[i]); o->cov[i][i] = 1e-12; }
        c.objects[k].clones = 20;
        snprintf(c.objects[k].name, sizeof c.objects[k].name, "o%d", k);
    }
    double est = mc_run_estimate_bytes(&c);
    const char *d3 = mkdir_tmp("espacio");
    mc_run(&c, d3, NULL, NULL, NULL, err, sizeof err);
    long total = 0;
    for (int k = 0; k < 63; k++) { snprintf(p, sizeof p, "%s/p%04d.csv", d3, k); total += file_size(p); }
    snprintf(p, sizeof p, "%s/energy.csv", d3);
    total += file_size(p);
    printf("ESPACIO: estimado %.2f MB, escrito %.2f MB (%d partículas, %d muestras, %d columnas)\n", est / 1e6,
           total / 1e6, mc_run_particles(&c), mc_run_samples(&c), mc_run_columns(c.out.fields));
    near("estimación del espacio", est / total, 1, 0.15);
    mc_run_config_free(&c);
}

/* El paso recomendado: 1/40 del período más corto; uno más largo no se acepta y la salida nunca es más fina. */
static void step_rules(void)
{
    McRunConfig c;
    mc_run_config_default(&c);
    c.nobjects = 1;
    c.objects = calloc(1, sizeof(McObjectSpec));
    c.objects[0].orbit = test_orbit();
    int who;
    double rec = mc_run_recommended_step(&c, &who);
    near("paso recomendado con Mercurio", rec, 87.969 / 20, 1e-12);
    near("el período más corto es el de Mercurio", who, MC_MERCURY, 0);
    c.step_days = 10;
    near("un paso más largo no se acepta", mc_run_step(&c), rec, 0);
    c.step_days = 0.5;
    near("un paso más corto sí", mc_run_step(&c), 0.5, 0);
    c.out.interval_days = 0.1;
    near("la salida nunca más fina que el paso", mc_run_interval(&c), 0.5, 0);
    c.problem = MC_PROBLEM_THREE;
    c.planet3 = MC_SATURN;
    c.step_days = NAN;
    rec = mc_run_recommended_step(&c, &who);
    near("3 cuerpos: el objeto manda", who, MC_NBODIES, 0);
    c.problem = MC_PROBLEM_N;
    c.step_days = NAN;
    c.out.interval_days = NAN;
    c.years = 100;
    near("salida propuesta: diez pasos", mc_run_interval(&c), 10 * 87.969 / 20, 1e-9);
    c.years = 1e6;
    near("salida propuesta: no más de 5000 muestras", mc_run_samples(&c), 5001, 1);
    printf("PASO: recomendado %.3f días con Mercurio\n", 87.969 / 20);
    mc_run_config_free(&c);
}

/* Una libración 3:2 sintética: σ = 3λ − 2λ′ − ϖ = 180° + 20° sen(2π t / 3000 d). */
static void resonance_synthetic(void)
{
    int n = 2000;
    double *t = malloc(sizeof(double) * n);
    float *a = malloc(sizeof(float) * n), *ap = malloc(sizeof(float) * n), *z = calloc(n, sizeof(float)),
          *m = malloc(sizeof(float) * n), *lp = malloc(sizeof(float) * n), *e = calloc(n, sizeof(float)),
          *sg = malloc(sizeof(float) * n);
    double np = MC_TWO_PI / 4332.59;
    for (int k = 0; k < n; k++) {
        t[k] = MC_J2000 + k * 30.0;
        double sigma = MC_PI + 20 * MC_DEG * sin(MC_TWO_PI * k * 30.0 / 3000);
        double lam_p = np * k * 30.0;
        lp[k] = (float)mc_norm(lam_p);
        m[k] = (float)mc_norm((2 * lam_p + sigma) / 3);
        a[k] = (float)(5.2026 * pow(1.5, 2.0 / 3.0));
        ap[k] = 5.2026f;
    }
    McResonance r[8];
    int nr = mc_resonances_find(n, t, a, z, z, m, ap, lp, 0, r, 8);
    near("una resonancia", nr, 1, 0);
    if (nr) {
        near("3:2 u", r[0].u, 3, 0);
        near("3:2 w", r[0].w, 2, 0);
        near("3:2 centro", fabs(r[0].center), 180, 3);
        near("3:2 amplitud", r[0].amp, 20, 3);
    }
    mc_critical_angle(n, z, z, m, e, lp, 3, 2, sg);
    near("σ en la muestra 25 (1/4 de libración)", sg[25], 200, 0.5);
    int u[5], w[5];
    mc_near_fractions(1.502, 5, u, w);
    near("fracción más cercana a 1.502: 3/2", u[0] * 10 + w[0], 32, 0);
    printf("RESONANCIA 3:2: centro %.1f°, amplitud %.1f°\n", nr ? r[0].center : NAN, nr ? r[0].amp : NAN);
    free(t); free(a); free(ap); free(z); free(m); free(lp); free(e); free(sg);
}

/* run.json escrito y leído. */
static void run_file(void)
{
    McRunConfig c, d;
    mc_run_config_default(&c);
    c.problem = MC_PROBLEM_THREE; c.planet3 = MC_SATURN; c.circular3 = 0;
    snprintf(c.title, sizeof c.title, "Integración «7»");
    c.years = -1234.5; c.step_days = 3.25; c.out.fields = MC_OUT_COMETARY | MC_OUT_CARTESIAN; c.out.format = MC_FORMAT_BIN32;
    c.nobjects = 1;
    c.objects = calloc(1, sizeof(McObjectSpec));
    snprintf(c.objects[0].name, sizeof c.objects[0].name, "1P/Halley \"prueba\"");
    c.objects[0].comet = 1; c.objects[0].clones = 7; c.objects[0].clone_mode = MC_CLONES_LOV;
    c.objects[0].orbit = test_orbit();
    c.objects[0].orbit.has_ng = 1;
    c.objects[0].orbit.ng = mc_nongrav_comet(1.2e-9, -3.4e-10, 0);
    c.objects[0].orbit.ncov = 6;
    for (int i = 0; i < 6; i++) { snprintf(c.objects[0].orbit.cov_labels[i], 8, "x%d", i); c.objects[0].orbit.cov[i][5 - i] = 1e-9 * (i + 1); }
    char p[600], err[256];
    snprintf(p, sizeof p, "%s/run.json", tmpdir);
    mc_run_config_write(&c, p);
    int rc = mc_run_config_read(&d, p, err, sizeof err);
    near("run.json se lee", rc, 0, 0);
    near("run.json años", d.years, c.years, 0);
    near("run.json paso", d.step_days, 3.25, 0);
    checks++;
    if (strcmp(d.title, c.title)) { fails++; printf("FALLA run.json título: %s\n", d.title); }
    near("run.json problema", d.problem, MC_PROBLEM_THREE, 0);
    near("run.json planeta", d.planet3, MC_SATURN, 0);
    near("run.json campos", d.out.fields, c.out.fields, 0);
    near("run.json formato", d.out.format, MC_FORMAT_BIN32, 0);
    near("run.json A1", d.objects[0].orbit.ng.a1, 1.2e-9, 0);
    near("run.json covarianza", d.objects[0].orbit.cov[3][2], 4e-9, 0);
    near("run.json clones", d.objects[0].clones, 7, 0);
    checks++;
    if (strcmp(d.objects[0].name, c.objects[0].name)) { fails++; printf("FALLA run.json nombre: %s\n", d.objects[0].name); }
    printf("RUN.JSON: ok\n");
    mc_run_config_free(&c);
    mc_run_config_free(&d);
}

/* Una respuesta del SBDB con la forma de la verdadera (valores inventados). */
static void sbdb_parse(void)
{
    const char *js =
        "{\"object\":{\"fullname\":\"  9999 Prueba (1999 AB)\",\"des\":\"9999\",\"kind\":\"an\",\"neo\":true,"
        "\"pha\":false,\"orbit_class\":{\"name\":\"Apollo\"}},"
        "\"orbit\":{\"epoch\":\"2461000.5\",\"data_arc\":\"8000\",\"n_obs_used\":\"1234\",\"condition_code\":\"0\","
        "\"elements\":[{\"name\":\"e\",\"value\":\"0.19\"},{\"name\":\"q\",\"value\":\"0.746\"},"
        "{\"name\":\"tp\",\"value\":\"2461050.5\"},{\"name\":\"om\",\"value\":\"204\"},"
        "{\"name\":\"w\",\"value\":\"126\"},{\"name\":\"i\",\"value\":\"3.34\"}],"
        "\"model_pars\":[{\"name\":\"A2\",\"value\":\"-2.9E-14\"}],"
        "\"covariance\":{\"epoch\":\"2461000.5\",\"labels\":[\"e\",\"q\",\"tp\",\"node\",\"peri\",\"i\",\"A2\"],"
        "\"data\":[[\"1e-16\",\"0\",\"0\",\"0\",\"0\",\"0\",\"0\"],[\"0\",\"1e-16\",\"0\",\"0\",\"0\",\"0\",\"0\"],"
        "[\"0\",\"0\",\"1e-10\",\"0\",\"0\",\"0\",\"0\"],[\"0\",\"0\",\"0\",\"1e-12\",\"0\",\"0\",\"0\"],"
        "[\"0\",\"0\",\"0\",\"0\",\"1e-12\",\"0\",\"0\"],[\"0\",\"0\",\"0\",\"0\",\"0\",\"1e-12\",\"0\"],"
        "[\"0\",\"0\",\"0\",\"0\",\"0\",\"0\",\"1e-30\"]],"
        "\"elements\":[{\"name\":\"e\",\"value\":\"0.19\"},{\"name\":\"q\",\"value\":\"0.746\"}]}},"
        "\"phys_par\":[{\"name\":\"diameter\",\"value\":\"0.49\"}]}";
    McSbdbObject o;
    char err[512];
    int rc = mc_sbdb_parse(js, &o, err, sizeof err);
    near("SBDB se lee", rc, 0, 0);
    near("SBDB q", o.orbit.q, 0.746, 0);
    near("SBDB nodo", o.orbit.node, 204, 0);
    near("SBDB A2", o.orbit.ng.a2, -2.9e-14, 0);
    near("SBDB covarianza", o.orbit.ncov, 7, 0);
    near("SBDB radio", o.radius_km, 0.245, 1e-12);
    checks++;
    if (strcmp(o.name, "9999 Prueba (1999 AB)") || strcmp(o.orbit.cov_labels[6], "A2")) { fails++; printf("FALLA SBDB nombre\n"); }
    const char *many = "{\"code\":\"300\",\"message\":\"specified search matched multiple objects\","
                       "\"list\":[{\"pdes\":\"1P\",\"name\":\"1P/Halley\"},{\"pdes\":\"C/1982 U1\",\"name\":\"Halley-A\"}]}";
    rc = mc_sbdb_parse(many, &o, err, sizeof err);
    near("SBDB varios", rc, -2, 0);
    const char *hz = "{\"result\":\"...\\n$$SOE\\n2461000.500000000, A.D. 2025-Nov-21 00:00:00.0000,  1.0E+00, -2.5E-01,"
                     " 3.0E-04, 4.0E-03, 1.7E-02, -2.0E-07,\\n$$EOE\\n\"}";
    double s[6];
    rc = mc_horizons_parse(hz, s);
    near("Horizons se lee", rc, 0, 0);
    near("Horizons vy", s[4], 1.7e-2, 0);
    printf("SBDB y HORIZONS: ok\n");
}

int main(void)
{
    elements_round_trip();
    kepler_equation();
    tisserand();
    char err[1300];
    if (mc_ephem_load(err, sizeof err) < 0) { printf("FALLA %s\n", err); return 1; }
    snprintf(tmpdir, sizeof tmpdir, "/tmp/mechanica-test-%d", (int)getpid());
    mkdir(tmpdir, 0755);
    ias15_two_body();
    ias15_close_flyby();
    planets_energy();
    mars_as_particle();
    clones_covariance();
    restricted_jacobi();
    two_body_run();
    common_epoch_and_size();
    run_file();
    step_rules();
    resonance_synthetic();
    sbdb_parse();
    printf("%d comprobaciones, %d fallas\n", checks, fails);
    if (!fails && sas_rmtree(tmpdir) != 0) printf("no se pudo borrar %s\n", tmpdir);
    return fails ? 1 : 0;
}
