/* Mechanica — resonancias de movimientos medios. Ver resonance.h.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "resonance.h"
#include "consts.h"
#include "kepler.h"

#include <math.h>
#include <stdlib.h>

static int gcd(int a, int b) { return b == 0 ? a : gcd(b, a % b); }

void mc_critical_angle(int n, const float *node, const float *peri, const float *m, const float *e, const float *lambda_p,
                       int u, int w, float *out)
{
    for (int k = 0; k < n; k++) {
        double lam = (double)node[k] + peri[k] + m[k], varpi = (double)node[k] + peri[k], lp = lambda_p[k];
        out[k] = isnan(lam) || isnan(lp) || !(e[k] < 1) ? NAN : (float)(mc_norm(u * lam - w * lp - (u - w) * varpi) / MC_DEG);
    }
}

typedef struct { int u, w; double score; } Frac;

static int cmp_frac(const void *x, const void *y)
{
    const Frac *a = x, *b = y;
    return a->score < b->score ? -1 : a->score > b->score;
}

int mc_near_fractions(double ratio, int max, int *u, int *w)
{
    Frac all[81];
    int n = 0;
    for (int p = 1; p <= 9; p++)
        for (int q = 1; q <= 9; q++)
            if (abs(p - q) <= 4 && gcd(p, q) == 1)
                all[n++] = (Frac){ p, q, fabs(log(ratio) - log((double)p / q)) * (1 + 0.15 * abs(p - q)) };
    qsort(all, (size_t)n, sizeof *all, cmp_frac);
    int k = 0;
    for (; k < max && k < n; k++) { u[k] = all[k].u; w[k] = all[k].w; }
    return k;
}

/* El hueco vacío más grande entre ángulos (radianes) y el centro del arco ocupado. */
static double largest_gap(double *ang, int n, double *center)
{
    for (int i = 1; i < n; i++) {   /* inserción: n chico */
        double v = ang[i];
        int j = i - 1;
        while (j >= 0 && ang[j] > v) { ang[j + 1] = ang[j]; j--; }
        ang[j + 1] = v;
    }
    double gap = ang[0] + MC_TWO_PI - ang[n - 1], after = ang[0];
    for (int k = 1; k < n; k++) {
        double g = ang[k] - ang[k - 1];
        if (g > gap) { gap = g; after = ang[k]; }
    }
    double c = mc_norm(after + (MC_TWO_PI - gap) / 2);
    *center = c > MC_PI ? c - MC_TWO_PI : c;
    return gap;
}

/* Los candidatos u/w (u, w ≤ 7, orden ≤ 3), de orden bajo primero. */
static int candidates(int *cu, int *cw)
{
    int n = 0;
    for (int ord = 0; ord <= 3; ord++)
        for (int s = 2; s <= 14; s++)
            for (int p = 1; p <= 7; p++) {
                int q = s - p;
                if (q < 1 || q > 7 || abs(p - q) != ord || gcd(p, q) != 1) continue;
                cu[n] = p; cw[n] = q; n++;
            }
    return n;
}

int mc_resonances_find(int n, const double *times, const float *a, const float *node, const float *peri, const float *m,
                       const float *ap, const float *lambda_p, int planet, McResonance *out, int max)
{
    const double tol = 0.015, min_gap = 100 * MC_DEG;
    if (n < 40 || max <= 0) return 0;
    int cu[64], cw[64], nc = candidates(cu, cw);
    int win = n / 60 > 20 ? n / 60 : 20;
    int nh = 0, cap = n / win + 1;
    int *hs = malloc(sizeof(int) * (size_t)cap), *he = malloc(sizeof(int) * (size_t)cap), *hc = malloc(sizeof(int) * (size_t)cap);
    double *ang = malloc(sizeof(double) * (size_t)n);
#define SIGMA(k, U, W) mc_norm((U) * ((double)node[k] + peri[k] + m[k]) - (W) * (double)lambda_p[k] - ((U) - (W)) * ((double)node[k] + peri[k]))
    for (int start = 0; start + win <= n; start += win) {
        double sa = 0, sp = 0;
        int cnt = 0;
        for (int k = start; k < start + win; k++) {
            if (isnan(a[k]) || isnan(ap[k]) || a[k] <= 0) continue;
            sa += a[k]; sp += ap[k]; cnt++;
        }
        if (cnt != win) continue;
        double ratio = pow(sa / sp, 1.5);
        int c = -1;
        for (int q = 0; q < nc && c < 0; q++)
            if (fabs(ratio - (double)cu[q] / cw[q]) / ((double)cu[q] / cw[q]) <= tol) c = q;
        if (c < 0) continue;
        for (int j = 0; j < win; j++) ang[j] = SIGMA(start + j, cu[c], cw[c]);
        double center;
        if (largest_gap(ang, win, &center) >= min_gap) { hs[nh] = start; he[nh] = start + win; hc[nh] = c; nh++; }
    }
    int found = 0;
    for (int k = 0; k < nh && found < max;) {
        int q = k;
        while (q + 1 < nh && hs[q + 1] == he[q] && hc[q + 1] == hc[k]) q++;
        if (q > k) {
            int s0 = hs[k], s1 = he[q], c = hc[k];
            for (int j = s0; j < s1; j++) ang[j - s0] = SIGMA(j, cu[c], cw[c]);
            double center, gap = largest_gap(ang, s1 - s0, &center);
            if (gap >= min_gap)
                out[found++] = (McResonance){ planet, cu[c], cw[c], times[s0], times[s1 - 1], center / MC_DEG,
                                              (MC_TWO_PI - gap) / 2 / MC_DEG };
        }
        k = q + 1;
    }
#undef SIGMA
    free(hs); free(he); free(hc); free(ang);
    return found;
}
