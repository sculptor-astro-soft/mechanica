/* Mechanica — VSOP87A y ELP/MPP02. Ver ephem.h.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "ephem.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ VSOP87A */

/* Una coordenada de un cuerpo: para cada potencia de t, términos A cos(B + C t). */
typedef struct { int n; unsigned char *pw; double *a, *b, *c; } Series;

static const char *VSOP_BODIES[8] = { "mercury", "venus", "earth", "mars", "jupiter", "saturn", "uranus", "neptune" };
static Series vsop[8][3];

/* ------------------------------------------------------------------ ELP/MPP02 */

typedef struct { int n; int *i; double *a; } Main;            /* i: 4 multiplicadores por término */
typedef struct { int n; int *i; double *a, *ph; } Pert;       /* i: 13 por término */

static Main main_s[3];                  /* long, lat, dist */
static Pert pert_s[11];
static const char *PERT_KEYS[11] = { "longT0", "longT1", "longT2", "longT3", "latT0", "latT1", "latT2",
                                     "distT0", "distT1", "distT2", "distT3" };

static char ephem_dir[1024] = "data/ephem";
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int loaded;            /* 1 bien, −1 error */
static char load_err[1200];

void mc_ephem_set_dir(const char *dir) { snprintf(ephem_dir, sizeof ephem_dir, "%s", dir); }

static void push_series(Series *s, int *cap, int pw, double a, double b, double c)
{
    if (s->n == *cap) {
        *cap = *cap ? *cap * 2 : 256;
        s->pw = realloc(s->pw, (size_t)*cap);
        s->a = realloc(s->a, sizeof(double) * (size_t)*cap);
        s->b = realloc(s->b, sizeof(double) * (size_t)*cap);
        s->c = realloc(s->c, sizeof(double) * (size_t)*cap);
    }
    s->pw[s->n] = (unsigned char)pw; s->a[s->n] = a; s->b[s->n] = b; s->c[s->n] = c;
    s->n++;
}

static int load_vsop(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    static int cap[8][3];
    char line[256], body[16], coord[4];
    int pw;
    double a, b, c;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        if (sscanf(line, "%15s %3s %d %lf %lf %lf", body, coord, &pw, &a, &b, &c) != 6) continue;
        int bi = -1;
        for (int k = 0; k < 8; k++) if (!strcmp(body, VSOP_BODIES[k])) bi = k;
        int ci = coord[0] - 'x';
        if (bi < 0 || ci < 0 || ci > 2 || pw < 0 || pw > 5) continue;
        push_series(&vsop[bi][ci], &cap[bi][ci], pw, a, b, c);
    }
    fclose(f);
    return vsop[2][0].n > 0 ? 0 : -1;
}

static int load_elp(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    static int capm[3], capp[11];
    char line[512], kind[4], key[16];
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        int off = 0;
        if (sscanf(line, "%3s %15s%n", kind, key, &off) != 2) continue;
        const char *p = line + off;
        if (kind[0] == 'M') {
            int idx = !strcmp(key, "long") ? 0 : !strcmp(key, "lat") ? 1 : !strcmp(key, "dist") ? 2 : -1;
            if (idx < 0) continue;
            int m[4];
            double a;
            if (sscanf(p, "%d %d %d %d %lf", &m[0], &m[1], &m[2], &m[3], &a) != 5) continue;
            Main *s = &main_s[idx];
            if (s->n == capm[idx]) {
                capm[idx] = capm[idx] ? capm[idx] * 2 : 256;
                s->i = realloc(s->i, sizeof(int) * 4 * (size_t)capm[idx]);
                s->a = realloc(s->a, sizeof(double) * (size_t)capm[idx]);
            }
            memcpy(s->i + 4 * s->n, m, sizeof m);
            s->a[s->n++] = a;
        } else {
            int idx = -1;
            for (int k = 0; k < 11; k++) if (!strcmp(key, PERT_KEYS[k])) idx = k;
            if (idx < 0) continue;
            int m[13], used, pos = 0;
            int ok = 1;
            for (int k = 0; k < 13 && ok; k++) {
                if (sscanf(p + pos, "%d%n", &m[k], &used) != 1) ok = 0;
                pos += used;
            }
            double a, ph;
            if (!ok || sscanf(p + pos, "%lf %lf", &a, &ph) != 2) continue;
            Pert *s = &pert_s[idx];
            if (s->n == capp[idx]) {
                capp[idx] = capp[idx] ? capp[idx] * 2 : 128;
                s->i = realloc(s->i, sizeof(int) * 13 * (size_t)capp[idx]);
                s->a = realloc(s->a, sizeof(double) * (size_t)capp[idx]);
                s->ph = realloc(s->ph, sizeof(double) * (size_t)capp[idx]);
            }
            memcpy(s->i + 13 * s->n, m, sizeof m);
            s->a[s->n] = a; s->ph[s->n] = ph;
            s->n++;
        }
    }
    fclose(f);
    return main_s[0].n > 0 ? 0 : -1;
}

int mc_ephem_load(char *err, int errlen)
{
    pthread_mutex_lock(&lock);
    if (!loaded) {
        char p[1100];
        snprintf(p, sizeof p, "%s/vsop87a.txt", ephem_dir);
        if (load_vsop(p) < 0) { loaded = -1; snprintf(load_err, sizeof load_err, "no se puede leer %s", p); }
        else {
            snprintf(p, sizeof p, "%s/elpmpp02.txt", ephem_dir);
            if (load_elp(p) < 0) { loaded = -1; snprintf(load_err, sizeof load_err, "no se puede leer %s", p); }
            else loaded = 1;
        }
    }
    int r = loaded;
    pthread_mutex_unlock(&lock);
    if (r < 0 && err) snprintf(err, (size_t)errlen, "%s", load_err);
    return r > 0 ? 0 : -1;
}

static double vsop_sum(const Series *s, double tm)
{
    double by[6] = { 0 };
    for (int k = 0; k < s->n; k++) by[s->pw[k]] += s->a[k] * cos(s->b[k] + s->c[k] * tm);
    double r = 0;
    for (int p = 5; p >= 0; p--) r = r * tm + by[p];
    return r;
}

static void vsop_helio(int bi, double tm, double out[3])
{
    for (int c = 0; c < 3; c++) out[c] = vsop_sum(&vsop[bi][c], tm);
}

/* ---- ELP/MPP02 con los parámetros ajustados a DE405/DE406 (como la versión C++ de Yuk Tung Liu) ---- */

#define SEC (MC_PI / 648000.0)
static const double Dw1_0 = -0.07008, Dw2_0 = 0.20794, Dw3_0 = -0.07215, Deart_0 = -0.00033, Dperi = -0.00749,
    Dw1_1 = -0.35106, Dgam = 0.00085, De = -0.00006, Deart_1 = 0.00732, Dep = 0.00224, Dw2_1 = 0.08017,
    Dw3_1 = -0.04317, Dw1_2 = -0.03743, Dw1_3 = -0.00018865, Dw1_4 = -0.00001024, Dw2_2 = 0.00470602,
    Dw2_3 = -0.00025213, Dw3_2 = -0.00261070, Dw3_3 = -0.00010712;

static double mod2pi(double x) { return x - MC_TWO_PI * floor((x + MC_PI) / MC_TWO_PI); }

static void elp_cw(double *cw2, double *cw3)
{
    double am = 0.074801329, alpha = 0.002571881, xa = 2.0 * alpha / 3.0;
    double bp[5][2] = { { 0.311079095, -0.103837907 }, { -0.004482398, 0.000668287 }, { -0.001102485, -0.001298072 },
                        { 0.001056062, -0.000178028 }, { 0.000050928, -0.000037342 } };
    double w11 = (1732559343.73604 + Dw1_1) * SEC, w21 = (14643420.3171 + Dw2_1) * SEC, w31 = (-6967919.5383 + Dw3_1) * SEC;
    double x2 = w21 / w11, x3 = w31 / w11;
    double y2 = am * bp[0][0] + xa * bp[4][0], y3 = am * bp[0][1] + xa * bp[4][1];
    *cw2 = (x2 - y2) * Dw1_1 + y2 / am * Deart_1 + w11 * bp[1][0] * Dgam + w11 * bp[2][0] * De + w11 * bp[3][0] * Dep;
    *cw3 = (x3 - y3) * Dw1_1 + y3 / am * Deart_1 + w11 * bp[1][1] * Dgam + w11 * bp[2][1] * De + w11 * bp[3][1] * Dep;
}

static double pl(double d, double m, double s, double n, double t)
{
    return mod2pi((d + m / 60.0 + s / 3600.0) * MC_DEG + mod2pi(n * t * SEC));
}

/* W1, D, F, l, l', y Me Ve EM Ma Ju Sa Ur Ne zeta (el orden de los multiplicadores en el archivo). */
static void arguments(double t, double a[14])
{
    static double cw2, cw3;
    static int ready;
    if (!ready) { elp_cw(&cw2, &cw3); ready = 1; }
    double t2 = t * t, t3 = t * t2, t4 = t2 * t2;
    double w1 = (-142.0 + 18.0 / 60.0 + (59.95571 + Dw1_0) / 3600.0) * MC_DEG + mod2pi((1732559343.73604 + Dw1_1) * t * SEC) +
        mod2pi((-6.8084 + Dw1_2) * t2 * SEC) + mod2pi((0.006604 + Dw1_3) * t3 * SEC) + mod2pi((-3.169e-5 + Dw1_4) * t4 * SEC);
    double w2 = (83.0 + 21.0 / 60.0 + (11.67475 + Dw2_0) / 3600.0) * MC_DEG + mod2pi((14643420.3171 + Dw2_1 + cw2) * t * SEC) +
        mod2pi((-38.2631 + Dw2_2) * t2 * SEC) + mod2pi((-0.045047 + Dw2_3) * t3 * SEC) + mod2pi(0.00021301 * t4 * SEC);
    double w3 = (125.0 + 2.0 / 60.0 + (40.39816 + Dw3_0) / 3600.0) * MC_DEG + mod2pi((-6967919.5383 + Dw3_1 + cw3) * t * SEC) +
        mod2pi((6.359 + Dw3_2) * t2 * SEC) + mod2pi((0.007625 + Dw3_3) * t3 * SEC) + mod2pi(-3.586e-5 * t4 * SEC);
    double ea = (100.0 + 27.0 / 60.0 + (59.13885 + Deart_0) / 3600.0) * MC_DEG + mod2pi((129597742.293 + Deart_1) * t * SEC) +
        mod2pi(-0.0202 * t2 * SEC) + mod2pi(9e-6 * t3 * SEC) + mod2pi(1.5e-7 * t4 * SEC);
    double pomp = (102.0 + 56.0 / 60.0 + (14.45766 + Dperi) / 3600.0) * MC_DEG + mod2pi(1161.24342 * t * SEC) +
        mod2pi(0.529265 * t2 * SEC) + mod2pi(-1.1814e-4 * t3 * SEC) + mod2pi(1.1379e-5 * t4 * SEC);
    a[0] = mod2pi(w1); a[1] = mod2pi(w1 - ea + MC_PI); a[2] = mod2pi(w1 - w3); a[3] = mod2pi(w1 - w2); a[4] = mod2pi(ea - pomp);
    a[5] = pl(-108.0, 15.0, 3.216919, 538101628.66888, t);
    a[6] = pl(-179.0, 58.0, 44.758419, 210664136.45777, t);
    a[7] = pl(100.0, 27.0, 59.13885, 129597742.293, t);
    a[8] = pl(-5.0, 26.0, 3.642778, 68905077.65936, t);
    a[9] = pl(34.0, 21.0, 5.379392, 10925660.57335, t);
    a[10] = pl(50.0, 4.0, 38.902495, 4399609.33632, t);
    a[11] = pl(-46.0, 3.0, 4.354234, 1542482.57845, t);
    a[12] = pl(-56.0, 20.0, 56.808371, 786547.897, t);
    a[13] = mod2pi(w1 + 0.02438029560881907 * t);
}

static double main_sum(const Main *s, const double a[14], int cosine)
{
    double sum = 0;
    for (int k = 0; k < s->n; k++) {
        const int *m = s->i + 4 * k;
        double ph = m[0] * a[1] + m[1] * a[2] + m[2] * a[3] + m[3] * a[4];
        sum += s->a[k] * (cosine ? cos(ph) : sin(ph));
    }
    return sum;
}

static double pert_sum(int idx, const double a[14])
{
    const Pert *s = &pert_s[idx];
    double sum = 0;
    for (int k = 0; k < s->n; k++) {
        double ph = s->ph[k];
        const int *m = s->i + 13 * k;
        for (int j = 0; j < 13; j++) if (m[j]) ph += m[j] * a[j + 1];
        sum += s->a[k] * sin(ph);
    }
    return sum;
}

void mc_elp_position(double t, double out[3])
{
    double a[14];
    arguments(t, a);
    double t2 = t * t, t3 = t2 * t, t4 = t2 * t2, t5 = t2 * t3;
    double lon = a[0] + main_sum(&main_s[0], a, 0) + pert_sum(0, a) + mod2pi(pert_sum(1, a) * t) +
                 mod2pi(pert_sum(2, a) * t2) + mod2pi(pert_sum(3, a) * t3);
    double lat = main_sum(&main_s[1], a, 0) + pert_sum(4, a) + mod2pi(pert_sum(5, a) * t) + mod2pi(pert_sum(6, a) * t2);
    double ra0 = 384747.961370173 / 384747.980674318;
    double r = ra0 * (main_sum(&main_s[2], a, 1) + pert_sum(7, a) + pert_sum(8, a) * t + pert_sum(9, a) * t2 +
                      pert_sum(10, a) * t3);
    double x0 = r * cos(lon) * cos(lat), y0 = r * sin(lon) * cos(lat), z0 = r * sin(lat);
    /* de la eclíptica de la fecha de la teoría a la eclíptica J2000 (precesión de Laskar) */
    double p = 0.10180391e-4 * t + 0.47020439e-6 * t2 - 0.5417367e-9 * t3 - 0.2507948e-11 * t4 + 0.463486e-14 * t5;
    double q = -0.113469002e-3 * t + 0.12372674e-6 * t2 + 0.12654170e-8 * t3 - 0.1371808e-11 * t4 - 0.320334e-14 * t5;
    double sq = sqrt(1 - p * p - q * q);
    out[0] = (1 - 2 * p * p) * x0 + 2 * p * q * y0 + 2 * p * sq * z0;
    out[1] = 2 * p * q * x0 + (1 - 2 * q * q) * y0 - 2 * q * sq * z0;
    out[2] = -2 * p * sq * x0 + 2 * q * sq * y0 + (1 - 2 * p * p - 2 * q * q) * z0;
}

/* ------------------------------------------------------------------ estados */

void mc_ephem_helio_pos(McBodyId b, double jd, double out[3])
{
    double tm = (jd - MC_J2000) / 365250.0;
    if (mc_ephem_load(NULL, 0) < 0 || b == MC_SUN) { out[0] = out[1] = out[2] = 0; return; }
    switch (b) {
    case MC_MERCURY: vsop_helio(0, tm, out); return;
    case MC_VENUS: vsop_helio(1, tm, out); return;
    case MC_EARTH: vsop_helio(2, tm, out); return;
    case MC_MARS: vsop_helio(3, tm, out); return;
    case MC_JUPITER: vsop_helio(4, tm, out); return;
    case MC_SATURN: vsop_helio(5, tm, out); return;
    case MC_URANUS: vsop_helio(6, tm, out); return;
    case MC_NEPTUNE: vsop_helio(7, tm, out); return;
    case MC_MOON: case MC_EMB: {
        double e[3], m[3];
        vsop_helio(2, tm, e);
        mc_elp_position((jd - MC_J2000) / 36525.0, m);
        double f = b == MC_MOON ? 1.0 / MC_AU_KM
                                : MC_BODIES[MC_MOON].gm_km / (MC_BODIES[MC_EARTH].gm_km + MC_BODIES[MC_MOON].gm_km) / MC_AU_KM;
        for (int c = 0; c < 3; c++) out[c] = e[c] + m[c] * f;
        return;
    }
    default: out[0] = out[1] = out[2] = 0; return;
    }
}

void mc_ephem_helio_state(McBodyId b, double jd, double out[6])
{
    double h = b == MC_MOON ? 0.02 : 0.25;
    double p[3], p1[3], m1[3], p2[3], m2[3];
    mc_ephem_helio_pos(b, jd, p);
    mc_ephem_helio_pos(b, jd + h, p1); mc_ephem_helio_pos(b, jd - h, m1);
    mc_ephem_helio_pos(b, jd + 2 * h, p2); mc_ephem_helio_pos(b, jd - 2 * h, m2);
    for (int k = 0; k < 3; k++) {
        out[k] = p[k];
        out[3 + k] = (8 * (p1[k] - m1[k]) - (p2[k] - m2[k])) / (12 * h);
    }
}
