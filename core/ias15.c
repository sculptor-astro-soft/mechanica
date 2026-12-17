/* Mechanica — IAS15. Ver ias15.h.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "ias15.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Espaciado de Gauss–Radau (h₀ = 0). */
static const double H[8] = {
    0.0, 0.0562625605369221464656521910318, 0.180240691736892364987579942780, 0.352624717113169637373907769648,
    0.547153626330555383001448554766, 0.734210177215410531523210605558, 0.885320946839095768090359771030,
    0.977520613561287501891174488626,
};
/* P[n][k] = Pₖ(hₙ) con P₁ = τ, Pₖ = Pₖ₋₁ (τ − hₖ₋₁); C[k][pw] = coeficiente de τ^pw en Pₖ(τ); BIN binomiales. */
static double P[8][8], C[8][8], BIN[8][8];
static int tables_ready;

static void tables(void)
{
    if (tables_ready) return;
    for (int n = 0; n < 8; n++) {
        double p = H[n];
        P[n][1] = p;
        for (int k = 2; k <= 7; k++) { p *= (H[n] - H[k - 1]); P[n][k] = p; }
    }
    double poly[9] = { 0, 1 };   /* τ */
    int deg = 1;
    C[1][1] = 1.0;
    for (int k = 2; k <= 7; k++) {
        double r = H[k - 1], next[9] = { 0 };
        for (int i = 0; i <= deg; i++) { next[i + 1] += poly[i]; next[i] -= r * poly[i]; }
        deg++;
        memcpy(poly, next, sizeof poly);
        for (int pw = 1; pw <= k; pw++) C[k][pw] = poly[pw];
    }
    for (int m = 0; m < 8; m++)
        for (int k = 0; k < 8; k++) {
            double r = 1.0;
            if (k > m) r = 0.0;
            else for (int i = 1; i <= k; i++) r = r * (m - k + i) / i;
            BIN[m][k] = r;
        }
    tables_ready = 1;
}

McIas15 *mc_ias_new(int n3, McForce force, void *ctx, double epsilon)
{
    tables();
    McIas15 *s = calloc(1, sizeof *s);
    s->n3 = n3; s->force = force; s->ctx = ctx; s->epsilon = epsilon;
    s->min_dt = 1e-8; s->max_dt = INFINITY; s->dt = 1.0;
    /* un solo bloque: x v x0 v0 a0 xs vs f tmp + b g b_old (7 cada uno) */
    double *m = calloc((size_t)n3 * (9 + 21), sizeof(double));
    double **dst[] = { &s->x, &s->v, &s->x0, &s->v0, &s->a0, &s->xs, &s->vs, &s->f, &s->tmp };
    for (int i = 0; i < 9; i++) { *dst[i] = m; m += n3; }
    for (int k = 0; k < 7; k++) { s->b[k] = m; m += n3; s->g[k] = m; m += n3; s->b_old[k] = m; m += n3; }
    return s;
}

void mc_ias_free(McIas15 *s)
{
    if (!s) return;
    free(s->x);
    free(s);
}

static void clear_b(McIas15 *s)
{
    for (int k = 0; k < 7; k++) memset(s->b[k], 0, sizeof(double) * (size_t)s->n3);
}

void mc_ias_init(McIas15 *s, double t0, const double *x, const double *v, double dt0)
{
    s->t = t0; s->t_lo = 0; s->dt = dt0;
    memcpy(s->x, x, sizeof(double) * (size_t)s->n3);
    memcpy(s->v, v, sizeof(double) * (size_t)s->n3);
    for (int k = 0; k < 7; k++) {
        memset(s->b[k], 0, sizeof(double) * (size_t)s->n3);
        memset(s->b_old[k], 0, sizeof(double) * (size_t)s->n3);
        memset(s->g[k], 0, sizeof(double) * (size_t)s->n3);
    }
    s->started = 0;
}

static double sgn(double h) { return h < 0 ? -1.0 : 1.0; }

/* Nuevos b para un paso q veces el anterior, desde el polinomio anterior: Σ b_j (1 + qτ)^j en potencias de τ. */
static void predict(McIas15 *s, double q)
{
    if (!(fabs(q) <= 8.0)) { clear_b(s); return; }   /* después de un paso diminuto: empezar de cero */
    double qk = 1.0;
    for (int k = 1; k <= 7; k++) {
        qk *= q;
        for (int j = 0; j < s->n3; j++) {
            double sum = 0;
            for (int m = k; m <= 7; m++) sum += BIN[m][k] * s->b_old[m - 1][j];
            s->b[k - 1][j] = sum * qk;
        }
    }
}

/* g desde b: b_pw = Σ_{k ≥ pw} C[k][pw] g_k, triangular superior, resuelta desde la potencia más alta. */
static void to_g(McIas15 *s)
{
    for (int j = 0; j < s->n3; j++)
        for (int k = 7; k >= 1; k--) {
            double sum = s->b[k - 1][j];
            for (int m = k + 1; m <= 7; m++) sum -= C[m][k] * s->g[m - 1][j];
            s->g[k - 1][j] = sum / C[k][k];
        }
}

/* b desde g (solo cambian las columnas que dependen de g_n, pero es barato). */
static void to_b(McIas15 *s)
{
    for (int j = 0; j < s->n3; j++)
        for (int pw = 1; pw <= 7; pw++) {
            double sum = 0;
            for (int k = pw; k <= 7; k++) sum += C[k][pw] * s->g[k - 1][j];
            s->b[pw - 1][j] = sum;
        }
}

static void position_at(McIas15 *s, double u, double h)
{
    for (int j = 0; j < s->n3; j++) {
        double bj[7] = { s->b[0][j], s->b[1][j], s->b[2][j], s->b[3][j], s->b[4][j], s->b[5][j], s->b[6][j] };
        s->xs[j] = mc_poly_x(s->x0[j], s->v0[j], s->a0[j], bj, h, u);
        s->vs[j] = mc_poly_v(s->v0[j], s->a0[j], bj, h, u);
    }
}

/* Iteraciones del predictor–corrector en un paso de largo h; deja en f la fuerza al final del paso. */
static void iterate(McIas15 *s, double h)
{
    double prev = INFINITY;
    for (int it = 0; it < 12; it++) {
        double max_db = 0;
        for (int n = 1; n <= 7; n++) {
            position_at(s, H[n], h);
            s->force(s->ctx, s->t, s->t_lo + H[n] * h, s->xs, s->vs, s->f);
            s->force_calls++;
            if (n == 7) memcpy(s->tmp, s->b[6], sizeof(double) * (size_t)s->n3);
            for (int j = 0; j < s->n3; j++) {
                double r = s->f[j] - s->a0[j];
                for (int k = 1; k < n; k++) r -= s->g[k - 1][j] * P[n][k];
                s->g[n - 1][j] = r / P[n][n];
            }
            to_b(s);
            if (n == 7)
                for (int j = 0; j < s->n3; j++) { double d = fabs(s->b[6][j] - s->tmp[j]); if (d > max_db) max_db = d; }
        }
        double max_a = 0;
        for (int j = 0; j < s->n3; j++) if (fabs(s->f[j]) > max_a) max_a = fabs(s->f[j]);
        double err = max_a > 0 ? max_db / max_a : 0;
        if (err < 1e-16 || (it > 2 && err >= prev)) break;
        prev = err;
    }
}

/* El paso siguiente con el criterio de Pham, Rein & Spiegel (2024), el de REBOUND desde 2024: con la aceleración a,
 * el jerk j y el snap s de cada cuerpo al final del paso, τ² = 2|a|² / (|j|² + |a||s|), y el paso es
 * (5040 ε)^(1/7) τ con el τ más corto. Las derivadas salen de los coeficientes b de orden bajo; el criterio original
 * (|b₇| sobre |a|) amplifica el redondeo: en un encuentro cercano el error estimado no baja al achicar el paso y el
 * paso se hundía hasta el mínimo (Apophis en 2029: cientos de miles de pasos de una centésima de segundo).
 * Los grados de libertad van de a tres (x, y, z de cada cuerpo). */
static double next_step(const McIas15 *s, double h)
{
    double min_t2 = INFINITY;
    for (int i = 0; i + 2 < s->n3; i += 3) {
        double y2 = 0, y3 = 0, y4 = 0;
        for (int c = i; c < i + 3; c++) {
            double a = s->a0[c], j = 0, sn = 0;
            for (int k = 1; k <= 7; k++) {
                double b = s->b[k - 1][c];
                a += b;
                j += k * b;
                sn += k * (k - 1) * b;
            }
            y2 += a * a; y3 += j * j; y4 += sn * sn;
        }
        if (isnormal(y2)) {
            double t2 = 2 * y2 / (y3 + sqrt(y2 * y4));
            if (t2 < min_t2) min_t2 = t2;
        }
    }
    if (!isfinite(min_t2)) return 4 * h;   /* sin fuerzas: que crezca */
    return h * sqrt(min_t2) * pow(5040 * s->epsilon, 1.0 / 7.0);
}

double mc_ias_step(McIas15 *s, double limit)
{
    double h = s->dt;
    int shortened = 0;
    if (isfinite(limit)) {
        if (h * limit < 0) { h = -h; s->dt = h; }
        if (fabs(h) > fabs(limit)) { h = limit; shortened = 1; }
    }
    double requested = fabs(s->dt);
    if (fabs(h) > s->max_dt) h = s->max_dt * sgn(h);
    size_t nb = sizeof(double) * (size_t)s->n3;
    memcpy(s->x0, s->x, nb);
    memcpy(s->v0, s->v, nb);
    s->force(s->ctx, s->t, s->t_lo, s->x0, s->v0, s->a0);
    s->force_calls++;
    if (s->started) predict(s, h / s->last_done); else clear_b(s);
    for (;;) {
        to_g(s);
        iterate(s, h);
        double next = next_step(s, fabs(h));
        if (next < 0.25 * fabs(h) && fabs(h) > s->min_dt) {
            h = sgn(h) * fmax(next, s->min_dt);   /* rechazado: otra vez con el paso más corto */
            shortened = 0;
            if (s->started) predict(s, h / s->last_done); else clear_b(s);
            continue;
        }
        if (next > 4 * fabs(h)) next = 4 * fabs(h);
        s->last_t0 = s->t; s->last_t0_lo = s->t_lo; s->last_dt = h;
        for (int j = 0; j < s->n3; j++) {
            double bj[7] = { s->b[0][j], s->b[1][j], s->b[2][j], s->b[3][j], s->b[4][j], s->b[5][j], s->b[6][j] };
            s->x[j] = mc_poly_x(s->x0[j], s->v0[j], s->a0[j], bj, h, 1.0);
            s->v[j] = mc_poly_v(s->v0[j], s->a0[j], bj, h, 1.0);
        }
        /* t += h, compensado */
        double sum = s->t + h;
        double lo = fabs(s->t) >= fabs(h) ? (s->t - sum) + h : (h - sum) + s->t;
        s->t = sum; s->t_lo += lo;
        double renorm = s->t + s->t_lo;
        s->t_lo -= renorm - s->t; s->t = renorm;
        for (int k = 0; k < 7; k++) memcpy(s->b_old[k], s->b[k], nb);
        s->last_done = h;
        s->started = 1;
        /* un paso acortado para caer en un tiempo dado no achica el siguiente (salvo que haya costado igual) */
        int keep = shortened && next >= 4 * fabs(h) * 0.999;
        s->dt = sgn(h) * fmax(keep ? fmax(requested, next) : next, s->min_dt);
        s->steps++;
        return h;
    }
}

double mc_ias_fraction(const McIas15 *s, double time, double off)
{
    return ((time - s->last_t0) + (off - s->last_t0_lo)) / s->last_dt;
}

double mc_ias_dense_x(const McIas15 *s, double u, int j)
{
    double bj[7] = { s->b[0][j], s->b[1][j], s->b[2][j], s->b[3][j], s->b[4][j], s->b[5][j], s->b[6][j] };
    return mc_poly_x(s->x0[j], s->v0[j], s->a0[j], bj, s->last_dt, u);
}

double mc_ias_dense_v(const McIas15 *s, double u, int j)
{
    double bj[7] = { s->b[0][j], s->b[1][j], s->b[2][j], s->b[3][j], s->b[4][j], s->b[5][j], s->b[6][j] };
    return mc_poly_v(s->v0[j], s->a0[j], bj, s->last_dt, u);
}
