/* Mechanica — fuerzas además de la gravitación newtoniana: el término post-newtoniano del Sol y las fuerzas no
 * gravitacionales de Marsden, Sekanina y Yeomans (1973). Portado de Orbit Lab (engine/Forces.kt).
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_FORCES_H
#define MC_FORCES_H

/* a = g(r) (A1 r̂ + A2 t̂ + A3 n̂), g(r) = α (r/r₀)^−m (1 + (r/r₀)^n)^−k, A en au/d². Por omisión la g(r) del hielo
 * de agua de los cometas; los asteroides (Yarkovsky como A2) usan g = (1 au / r)². until_days: solo se aplican
 * dentro de esos días desde el comienzo (NaN = siempre). */
typedef struct {
    double a1, a2, a3;
    double alpha, r0, m, n, k;
    double until_days;
} McNonGrav;

McNonGrav mc_nongrav_comet(double a1, double a2, double a3);
McNonGrav mc_nongrav_asteroid(double a1, double a2, double a3);
int mc_nongrav_active(const McNonGrav *ng);
double mc_nongrav_g(const McNonGrav *ng, double r);

/* 1PN del Sol sobre un cuerpo de posición r y velocidad u heliocéntricas: a = GM/(c² r³) [(4GM/r − u²) r + 4 (r·u) u];
 * se suma a a[0..2]. */
void mc_force_relativity(double gm, const double r[3], const double u[3], double *a);
void mc_force_nongrav(const McNonGrav *ng, const double r[3], const double u[3], double *a);

#endif
