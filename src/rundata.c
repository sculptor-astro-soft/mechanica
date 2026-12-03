/* Mechanica — leer una corrida para las vistas. Ver rundata.h.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "rundata.h"
#include "../core/kepler.h"
#include "../core/run.h"

#include <glib.h>
#include <glib/gstdio.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

double rd_year(double jd) { return 2000.0 + (jd - MC_J2000) / MC_YEAR_D; }

void rd_date(double jd, char *out, int len)
{
    /* Meeus, cap. 7: del día juliano al calendario gregoriano */
    double z = floor(jd + 0.5), f = jd + 0.5 - z, a = z;
    if (z >= 2299161) { double al = floor((z - 1867216.25) / 36524.25); a = z + 1 + al - floor(al / 4); }
    double b = a + 1524, c = floor((b - 122.1) / 365.25), d = floor(365.25 * c), e = floor((b - d) / 30.6001);
    int day = (int)(b - d - floor(30.6001 * e) + f);
    int month = (int)(e < 14 ? e - 1 : e - 13);
    long year = (long)(month > 2 ? c - 4716 : c - 4715);
    snprintf(out, (size_t)len, "%ld-%02d-%02d", year, month, day);
}

static McBodyId body_key(const char *k)
{
    for (int b = 0; b < MC_NBODIES; b++) if (!strcmp(MC_BODIES[b].key, k)) return (McBodyId)b;
    return MC_NBODIES;
}

static float *nan_array(int n)
{
    float *v = malloc(sizeof(float) * (size_t)(n ? n : 1));
    for (int k = 0; k < n; k++) v[k] = NAN;
    return v;
}

/* Las columnas de las muestras: índice de cada nombre en la fila, o −1. */
enum { C_JD, C_A, C_Q, C_E, C_I, C_NODE, C_PERI, C_M, C_TP, C_X, C_Y, C_Z, C_VX, C_VY, C_VZ, C_QMIN, C_N };
static const char *CNAMES[C_N] = { "jd_tdb", "a_au", "q_au", "e", "i_deg", "node_deg", "peri_deg", "M_deg", "tp_jd",
                                   "x_au", "y_au", "z_au", "vx_au_d", "vy_au_d", "vz_au_d", "qmin_au" };

/* Una fila → los elementos de la muestra k. */
static void fill_row(RdParticle *p, int k, const double *row, const int *col, double *jd_out)
{
    double v[C_N];
    for (int c = 0; c < C_N; c++) v[c] = col[c] >= 0 ? row[col[c]] : NAN;
    *jd_out = v[C_JD];
    double a = v[C_A], e = v[C_E], i = v[C_I] * MC_DEG, node = v[C_NODE] * MC_DEG, peri = v[C_PERI] * MC_DEG,
           m = v[C_M] * MC_DEG, q = v[C_Q];
    if (isnan(e) && !isnan(v[C_X])) {
        double s[6] = { v[C_X], v[C_Y], v[C_Z], v[C_VX], v[C_VY], v[C_VZ] };
        McOsc o = mc_elements(MC_GM_SUN, s);
        a = o.a; e = o.e; i = o.i; node = o.node; peri = o.peri; m = o.m; q = o.q;
    }
    if (isnan(a) && !isnan(q) && !isnan(e)) a = e != 1 ? q / (1 - e) : NAN;
    if (isnan(m) && !isnan(v[C_TP]) && !isnan(a)) {
        double n = sqrt(MC_GM_SUN / fabs(a * a * a));
        m = n * (v[C_JD] - v[C_TP]);
        if (e < 1) m = mc_norm(m);
    }
    if (isnan(q) && !isnan(a)) q = a * (1 - e);
    p->a[k] = (float)a; p->e[k] = (float)e; p->i[k] = (float)i; p->node[k] = (float)node; p->peri[k] = (float)peri;
    p->m[k] = (float)m;
    p->qmin[k] = (float)(isnan(v[C_QMIN]) ? q : v[C_QMIN]);
}

static void alloc_particle(RdParticle *p, int ns)
{
    p->a = nan_array(ns); p->e = nan_array(ns); p->i = nan_array(ns); p->node = nan_array(ns);
    p->peri = nan_array(ns); p->m = nan_array(ns); p->qmin = nan_array(ns);
}

static int read_samples(RunData *r, RdParticle *p, const char *path, const char *format, const int *col, int ncols)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    double row[32];
    int k = 0;
    if (!strcmp(format, "csv")) {
        char line[4096];
        while (k < r->ns && fgets(line, sizeof line, f)) {
            if (line[0] == '#' || line[0] == 'j') continue;
            char *s = line;
            int c = 0;
            while (c < ncols && c < 32) {
                char *end;
                row[c++] = strtod(s, &end);
                if (*end != ',') break;
                s = end + 1;
            }
            if (c < ncols) continue;
            double jd;
            fill_row(p, k, row, col, &jd);
            if (k < r->ns) r->jd[k] = jd;
            k++;
        }
    } else if (!strcmp(format, "float64")) {
        while (k < r->ns && fread(row, sizeof(double), (size_t)ncols, f) == (size_t)ncols) {
            double jd;
            fill_row(p, k, row, col, &jd);
            r->jd[k] = jd;
            k++;
        }
    } else {
        float fr[32];
        while (k < r->ns && fread(row, sizeof(double), 1, f) == 1 && fread(fr, sizeof(float), (size_t)(ncols - 1), f) == (size_t)(ncols - 1)) {
            for (int c = 1; c < ncols; c++) row[c] = fr[c - 1];
            double jd;
            fill_row(p, k, row, col, &jd);
            r->jd[k] = jd;
            k++;
        }
    }
    fclose(f);
    return k;
}

static void read_planets(RunData *r)
{
    char *path = g_build_filename(r->dir, "planets.csv", NULL);
    FILE *f = fopen(path, "r");
    g_free(path);
    if (!f) return;
    char line[2048];
    int k = -1;
    double last_jd = NAN;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == 'j' || line[0] == '#') continue;
        char *s = line, *end;
        double jd = strtod(s, &end);
        if (*end != ',') continue;
        s = end + 1;
        char key[16];
        int n = 0;
        while (*s && *s != ',' && n < 15) key[n++] = *s++;
        key[n] = 0;
        if (*s != ',') continue;
        s++;
        double v[6];
        int ok = 1;
        for (int c = 0; c < 6 && ok; c++) { v[c] = strtod(s, &end); if (end == s) ok = 0; s = *end == ',' ? end + 1 : end; }
        if (!ok) continue;
        if (jd != last_jd) { k++; last_jd = jd; }
        if (k >= r->ns) break;
        McBodyId b = body_key(key);
        int pi = rd_planet(r, b);
        if (pi < 0) {
            if (b == MC_NBODIES) continue;
            r->pl = realloc(r->pl, sizeof(RdPlanet) * (size_t)(r->npl + 1));
            RdPlanet *p = &r->pl[r->npl];
            memset(p, 0, sizeof *p);
            p->body = b;
            p->a = nan_array(r->ns); p->e = nan_array(r->ns); p->i = nan_array(r->ns); p->node = nan_array(r->ns);
            p->peri = nan_array(r->ns); p->lambda = nan_array(r->ns);
            pi = r->npl++;
        }
        RdPlanet *p = &r->pl[pi];
        p->a[k] = (float)v[0]; p->e[k] = (float)v[1]; p->i[k] = (float)(v[2] * MC_DEG);
        p->node[k] = (float)(v[3] * MC_DEG); p->peri[k] = (float)(v[4] * MC_DEG);
        p->lambda[k] = (float)mc_norm((v[3] + v[4] + v[5]) * MC_DEG);
    }
    fclose(f);
    for (int q = 0; q < r->npl; q++) {
        double s = 0;
        int c = 0;
        for (int k2 = 0; k2 < r->ns; k2++) if (!isnan(r->pl[q].a[k2])) { s += r->pl[q].a[k2]; c++; }
        r->pl[q].a_mean = c ? s / c : NAN;
    }
}

static void read_encounters(RunData *r)
{
    char *path = g_build_filename(r->dir, "encounters.csv", NULL);
    FILE *f = fopen(path, "r");
    g_free(path);
    if (!f) return;
    char line[2048];
    int cap = 0;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == 'p') continue;
        RdEncounter e;
        memset(&e, 0, sizeof e);
        char key[16];
        int n = sscanf(line, "%d,%d,%d,%15[^,],%lf,%lf,%lf,%lf,%lf,%lf,%lf,%lf,%lf,%lf,%lf,%d,%lf,%lf,%lf,%lf,%lf,%lf", &e.particle,
                       &e.object, &e.clone, key, &e.jd, &e.dmin, &e.vrel, &e.a0, &e.e0, &e.q0, &e.i0, &e.a1, &e.e1, &e.q1, &e.i1,
                       &e.collision, &e.rel[0], &e.rel[1], &e.rel[2], &e.rel[3], &e.rel[4], &e.rel[5]);
        if (n < 16) continue;
        if (n < 22) e.rel[0] = NAN;
        e.body = body_key(key);
        if (e.body == MC_NBODIES) continue;
        if (r->nenc == cap) { cap = cap ? 2 * cap : 64; r->enc = realloc(r->enc, sizeof(RdEncounter) * (size_t)cap); }
        r->enc[r->nenc++] = e;
    }
    fclose(f);
}

static double dir_bytes(const char *dir)
{
    double total = 0;
    GDir *d = g_dir_open(dir, 0, NULL);
    if (!d) return 0;
    const char *n;
    while ((n = g_dir_read_name(d))) {
        char *f = g_build_filename(dir, n, NULL);
        struct stat st;
        if (g_stat(f, &st) == 0 && S_ISREG(st.st_mode)) total += (double)st.st_size;
        g_free(f);
    }
    g_dir_close(d);
    return total;
}

RunData *rd_load(const char *dir, char *err, int errlen)
{
    char *rp = g_build_filename(dir, "run.json", NULL), *sp = g_build_filename(dir, "summary.json", NULL);
    McRunConfig c;
    int ok = mc_run_config_read(&c, rp, err, errlen) == 0;
    g_free(rp);
    if (!ok) { g_free(sp); return NULL; }
    RunData *r = calloc(1, sizeof *r);
    snprintf(r->dir, sizeof r->dir, "%s", dir);
    snprintf(r->title, sizeof r->title, "%s", c.title);
    r->problem = c.problem;
    r->planet3 = c.planet3;
    r->circular3 = c.circular3;
    r->nobj = c.nobjects;
    r->names = calloc((size_t)c.nobjects, sizeof *r->names);
    r->comet = calloc((size_t)c.nobjects, sizeof(int));
    for (int k = 0; k < c.nobjects; k++) {
        snprintf(r->names[k], sizeof r->names[k], "%s", c.objects[k].name);
        r->comet[k] = c.objects[k].comet;
    }
    if (!r->title[0]) snprintf(r->title, sizeof r->title, "%s", r->nobj ? r->names[0] : "?");
    JVal *s = json_load(sp);
    g_free(sp);
    r->done = s != NULL;
    r->ns = s ? (int)json_num(json_get(json_get(s, "samples"), "count"), 0) : mc_run_samples(&c);
    if (r->ns < 1) r->ns = 1;
    r->jd = malloc(sizeof(double) * (size_t)r->ns);
    for (int k = 0; k < r->ns; k++) r->jd[k] = NAN;
    /* las partículas: del resumen, o (sin resumen) los archivos p0000… que haya */
    const JVal *ps = json_get(s, "particles"), *cols = json_get(json_get(s, "samples"), "columns");
    const char *format = json_str(json_get(json_get(s, "samples"), "format"), "csv");
    if (!strncmp(format, "float32", 7)) format = "float32";
    int col[C_N], ncols = json_len(cols);
    for (int q = 0; q < C_N; q++) {
        col[q] = -1;
        for (int k = 0; k < ncols; k++) if (!strcmp(json_str(json_at(cols, k), ""), CNAMES[q])) col[q] = k;
    }
    r->np = json_len(ps);
    r->p = calloc((size_t)(r->np ? r->np : 1), sizeof(RdParticle));
    for (int k = 0; k < r->np; k++) {
        const JVal *q = json_at(ps, k);
        RdParticle *p = &r->p[k];
        p->object = (int)json_num(json_get(q, "object"), 0);
        p->clone = (int)json_num(json_get(q, "clone"), 0);
        snprintf(p->fate, sizeof p->fate, "%s", json_str(json_get(q, "fate"), "active"));
        alloc_particle(p, r->ns);
        char *f = g_build_filename(dir, json_str(json_get(q, "file"), ""), NULL);
        p->n = read_samples(r, p, f, format, col, ncols);
        g_free(f);
    }
    /* los tiempos que falten (partículas que terminaron antes): la grilla es pareja */
    if (r->ns > 1 && !isnan(r->jd[0]) && !isnan(r->jd[1]))
        for (int k = 2; k < r->ns; k++) if (isnan(r->jd[k])) r->jd[k] = r->jd[0] + k * (r->jd[1] - r->jd[0]);
    json_free(s);
    read_planets(r);
    read_encounters(r);
    /* resonancias de las órbitas nominales con cada planeta (N cuerpos) */
    if (r->problem == MC_PROBLEM_N)
        for (int k = 0; k < r->np; k++) {
            RdParticle *p = &r->p[k];
            if (p->clone) continue;
            McResonance buf[64];
            for (int q = 0; q < r->npl; q++) {
                if (r->pl[q].body == MC_MOON) continue;
                int n = mc_resonances_find(p->n, r->jd, p->a, p->node, p->peri, p->m, r->pl[q].a, r->pl[q].lambda, q, buf, 64);
                if (!n) continue;
                p->res = realloc(p->res, sizeof(McResonance) * (size_t)(p->nres + n));
                memcpy(p->res + p->nres, buf, sizeof(McResonance) * (size_t)n);
                p->nres += n;
            }
        }
    r->bytes = dir_bytes(dir);
    mc_run_config_free(&c);
    return r;
}

void rd_free(RunData *r)
{
    if (!r) return;
    for (int k = 0; k < r->np; k++) {
        RdParticle *p = &r->p[k];
        free(p->a); free(p->e); free(p->i); free(p->node); free(p->peri); free(p->m); free(p->qmin); free(p->res);
    }
    for (int k = 0; k < r->npl; k++) {
        RdPlanet *p = &r->pl[k];
        free(p->a); free(p->e); free(p->i); free(p->node); free(p->peri); free(p->lambda);
    }
    free(r->p); free(r->pl); free(r->enc); free(r->jd); free(r->names); free(r->comet);
    free(r);
}

int rd_planet(const RunData *r, McBodyId b)
{
    for (int k = 0; k < r->npl; k++) if (r->pl[k].body == b) return k;
    return -1;
}

int rd_nominal(const RunData *r, int object)
{
    for (int k = 0; k < r->np; k++) if (r->p[k].object == object && r->p[k].clone == 0) return k;
    return -1;
}
