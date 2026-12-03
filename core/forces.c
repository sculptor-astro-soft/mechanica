/* Mechanica — fuerzas. Ver forces.h.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "forces.h"
#include "consts.h"

#include <math.h>

McNonGrav mc_nongrav_comet(double a1, double a2, double a3)
{
    return (McNonGrav){ a1, a2, a3, 0.1112620426, 2.808, 2.15, 5.093, 4.6142, NAN };
}

McNonGrav mc_nongrav_asteroid(double a1, double a2, double a3)
{
    return (McNonGrav){ a1, a2, a3, 1.0, 1.0, 2.0, 0.0, 0.0, NAN };
}

int mc_nongrav_active(const McNonGrav *ng) { return ng && (ng->a1 != 0 || ng->a2 != 0 || ng->a3 != 0); }

double mc_nongrav_g(const McNonGrav *ng, double r)
{
    double u = r / ng->r0;
    return ng->alpha * pow(u, -ng->m) * (ng->k == 0 ? 1.0 : pow(1 + pow(u, ng->n), -ng->k));
}

void mc_force_relativity(double gm, const double r[3], const double u[3], double *a)
{
    double r2 = r[0] * r[0] + r[1] * r[1] + r[2] * r[2];
    double rr = sqrt(r2);
    double u2 = u[0] * u[0] + u[1] * u[1] + u[2] * u[2];
    double ru = r[0] * u[0] + r[1] * u[1] + r[2] * u[2];
    double f = gm / (MC_C * MC_C * r2 * rr);
    double c1 = 4 * gm / rr - u2;
    for (int k = 0; k < 3; k++) a[k] += f * (c1 * r[k] + 4 * ru * u[k]);
}

void mc_force_nongrav(const McNonGrav *ng, const double r[3], const double u[3], double *a)
{
    double rr = sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    double g = mc_nongrav_g(ng, rr);
    /* vectores radial, normal (según r × u) y transversal (n × r) */
    double h[3] = { r[1] * u[2] - r[2] * u[1], r[2] * u[0] - r[0] * u[2], r[0] * u[1] - r[1] * u[0] };
    double hh = sqrt(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]);
    double e[3] = { r[0] / rr, r[1] / rr, r[2] / rr };
    double n[3] = { h[0] / hh, h[1] / hh, h[2] / hh };
    double t[3] = { n[1] * e[2] - n[2] * e[1], n[2] * e[0] - n[0] * e[2], n[0] * e[1] - n[1] * e[0] };
    for (int k = 0; k < 3; k++) a[k] += g * (ng->a1 * e[k] + ng->a2 * t[k] + ng->a3 * n[k]);
}
