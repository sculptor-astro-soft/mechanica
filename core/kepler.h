/* Mechanica — elementos orbitales ↔ estado cartesiano, para elipses, parábolas e hipérbolas.
 * Portado de Orbit Lab (engine/Kepler.kt). Sin GTK.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_KEPLER_H
#define MC_KEPLER_H

/* Elementos osculadores. Ángulos en radianes, a en au (a < 0 para una hipérbola). m es la anomalía media
 * (la hiperbólica si e > 1) y q la distancia al perihelio. */
typedef struct {
    double a, e, i, node, peri, m, q;
} McOsc;

double mc_norm(double x);                                   /* a 0 ≤ x < 2π */
double mc_eccentric(double mean, double e);                 /* E desde M (cualquier valor) y e < 1 */
double mc_hyperbolic(double m, double e);                   /* H desde M = e sinh H − H */

/* Estado (x, y, z, vx, vy, vz; au y au/d) desde elementos cometarios: q, e (cualquiera), i, Ω, ω (radianes),
 * tiempo del perihelio tp y tiempo t (días). */
void mc_state_from_cometary(double gm, double q, double e, double i, double node, double peri,
                            double tp, double t, double s[6]);
/* Estado desde los elementos clásicos con la anomalía media m en la época (hiperbólica si e > 1). */
void mc_state_from_elements(double gm, double a, double e, double i, double node, double peri, double m,
                            double s[6]);
/* Elementos osculadores de un estado respecto de un centro de parámetro gm. */
McOsc mc_elements(double gm, const double s[6]);

double mc_aphelion(const McOsc *o);                         /* Q; infinito si e ≥ 1 */
double mc_lambda(const McOsc *o);                           /* λ = Ω + ω + M, 0..2π */
double mc_varpi(const McOsc *o);                            /* ϖ = Ω + ω, 0..2π */
/* Parámetro de Tisserand respecto de un planeta de semieje ap (Júpiter: 5.2026 au); i en radianes.
 * NaN si a (1 − e²) < 0. */
double mc_tisserand(double a, double e, double i, double ap);
double mc_period(double gm, double a);                      /* días, a > 0 */

#endif
