/* Mechanica — elementos orbitales ↔ estado cartesiano. Ver kepler.h.
 * Portado de Orbit Lab (engine/Kepler.kt).
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "kepler.h"
#include "consts.h"

#include <math.h>

static double clamp(double x, double lo, double hi) { return x < lo ? lo : x > hi ? hi : x; }

double mc_norm(double x)
{
    double y = x - MC_TWO_PI * floor(x / MC_TWO_PI);
    return y >= MC_TWO_PI ? 0.0 : y;
}

double mc_eccentric(double mean, double e)
{
    double m = mc_norm(mean + MC_PI) - MC_PI;   /* −π..π */
    double x = e < 0.8 ? m : (m >= 0 ? MC_PI : -MC_PI);
    if (e >= 0.8 && fabs(m) < 0.2) x = cbrt(6 * m);   /* arranque cerca del perihelio para e alta */
    for (int k = 0; k < 60; k++) {
        double f = x - e * sin(x) - m;
        double fp = 1 - e * cos(x);
        double dx = -f / fp;
        /* corrección de Halley, con el paso acotado */
        double fpp = e * sin(x);
        dx = -f / (fp + 0.5 * dx * fpp);
        dx = clamp(dx, -1.0, 1.0);
        x += dx;
        if (fabs(dx) < 1e-15) break;
    }
    return x + (mean - m);
}

double mc_hyperbolic(double m, double e)
{
    double h = asinh(m / e);
    for (int k = 0; k < 100; k++) {
        double f = e * sinh(h) - h - m;
        double fp = e * cosh(h) - 1;
        double dh = clamp(-f / fp, -2.0, 2.0);
        h += dh;
        if (fabs(dh) < 1e-15 * (1 + fabs(h))) break;
    }
    return h;
}

static void perifocal_to_state(double gm, double p, double e, double nu, double i, double node, double peri,
                               double s[6])
{
    double r = p / (1 + e * cos(nu));
    double px = r * cos(nu), py = r * sin(nu);
    double k = sqrt(gm / p);
    double vx = -k * sin(nu), vy = k * (e + cos(nu));
    double cO = cos(node), sO = sin(node), cw = cos(peri), sw = sin(peri), ci = cos(i), si = sin(i);
    double r11 = cO * cw - sO * sw * ci, r12 = -cO * sw - sO * cw * ci;
    double r21 = sO * cw + cO * sw * ci, r22 = -sO * sw + cO * cw * ci;
    double r31 = sw * si, r32 = cw * si;
    s[0] = r11 * px + r12 * py; s[1] = r21 * px + r22 * py; s[2] = r31 * px + r32 * py;
    s[3] = r11 * vx + r12 * vy; s[4] = r21 * vx + r22 * vy; s[5] = r31 * vx + r32 * vy;
}

void mc_state_from_cometary(double gm, double q, double e, double i, double node, double peri,
                            double tp, double t, double s[6])
{
    double dt = t - tp, nu;
    if (fabs(e - 1.0) < 1e-9) {
        /* Barker: s + s³/3 = sqrt(gm / (2 q³)) dt con s = tan(ν/2) */
        double w = 1.5 * sqrt(gm / (2 * q * q * q)) * dt;
        double y = cbrt(w + sqrt(w * w + 1));
        nu = 2 * atan(y - 1 / y);
    } else if (e < 1.0) {
        double a = q / (1 - e), n = sqrt(gm / (a * a * a));
        double ea = mc_eccentric(n * dt, e);
        nu = 2 * atan2(sqrt(1 + e) * sin(ea / 2), sqrt(1 - e) * cos(ea / 2));
    } else {
        double a = q / (e - 1), n = sqrt(gm / (a * a * a));
        double h = mc_hyperbolic(n * dt, e);
        nu = 2 * atan(sqrt((e + 1) / (e - 1)) * tanh(h / 2));
    }
    perifocal_to_state(gm, q * (1 + e), e, nu, i, node, peri, s);
}

void mc_state_from_elements(double gm, double a, double e, double i, double node, double peri, double m,
                            double s[6])
{
    double nu;
    if (e < 1) {
        double ea = mc_eccentric(m, e);
        nu = 2 * atan2(sqrt(1 + e) * sin(ea / 2), sqrt(1 - e) * cos(ea / 2));
    } else {
        double h = mc_hyperbolic(m, e);
        nu = 2 * atan(sqrt((e + 1) / (e - 1)) * tanh(h / 2));
    }
    double p = e < 1 ? a * (1 - e * e) : fabs(a) * (e * e - 1);
    perifocal_to_state(gm, p, e, nu, i, node, peri, s);
}

McOsc mc_elements(double gm, const double s[6])
{
    double x = s[0], y = s[1], z = s[2], vx = s[3], vy = s[4], vz = s[5];
    double r = sqrt(x * x + y * y + z * z);
    double v2 = vx * vx + vy * vy + vz * vz;
    double hx = y * vz - z * vy, hy = z * vx - x * vz, hz = x * vy - y * vx;
    double h = sqrt(hx * hx + hy * hy + hz * hz);
    double rv = x * vx + y * vy + z * vz;
    double ex = (vy * hz - vz * hy) / gm - x / r;
    double ey = (vz * hx - vx * hz) / gm - y / r;
    double ez = (vx * hy - vy * hx) / gm - z / r;
    double e = sqrt(ex * ex + ey * ey + ez * ez);
    double energy = v2 / 2 - gm / r;
    McOsc o;
    o.a = -gm / (2 * energy);
    o.e = e;
    o.i = acos(clamp(hz / h, -1.0, 1.0));
    double nx = -hy, ny = hx, n = sqrt(nx * nx + ny * ny);
    o.node = n > 1e-14 * h ? mc_norm(atan2(ny, nx)) : 0.0;
    /* argumento de la latitud y anomalía verdadera */
    double u, sgn = hz >= 0 ? 1.0 : -1.0;
    if (n > 1e-14 * h) {
        double cu = (x * nx + y * ny) / (r * n);
        double su = z / (r * sin(o.i));
        u = sin(o.i) > 1e-12 ? atan2(su, cu) : atan2(y, x) * sgn - o.node;
    } else u = atan2(y, x) * sgn;
    double nu;
    if (e > 1e-12) {
        double ce = (ex * x + ey * y + ez * z) / (e * r);
        double f = acos(clamp(ce, -1.0, 1.0));
        if (rv < 0) f = MC_TWO_PI - f;
        nu = f;
        o.peri = mc_norm(u - f);
    } else { nu = mc_norm(u); o.peri = 0.0; }
    if (e < 1) {
        double ea = 2 * atan2(sqrt(1 - e) * sin(nu / 2), sqrt(1 + e) * cos(nu / 2));
        o.m = mc_norm(ea - e * sin(ea));
    } else if (e > 1) {
        double t = tan(nu / 2) * sqrt((e - 1) / (e + 1));
        double hh = 2 * atanh(clamp(t, -1 + 1e-16, 1 - 1e-16));
        o.m = e * sinh(hh) - hh;
    } else o.m = 0.0;
    o.q = h * h / gm / (1 + e);
    return o;
}

double mc_aphelion(const McOsc *o) { return o->e < 1 ? o->a * (1 + o->e) : INFINITY; }
double mc_lambda(const McOsc *o) { return mc_norm(o->node + o->peri + o->m); }
double mc_varpi(const McOsc *o) { return mc_norm(o->node + o->peri); }

double mc_tisserand(double a, double e, double i, double ap)
{
    double k = a / ap * (1 - e * e);
    if (k < 0) return NAN;
    return ap / a + 2 * cos(i) * sqrt(k);
}

double mc_period(double gm, double a) { return MC_TWO_PI * sqrt(a * a * a / gm); }
