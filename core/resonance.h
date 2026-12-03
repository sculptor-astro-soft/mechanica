/* Mechanica — resonancias de movimientos medios en las muestras de una corrida: el ángulo crítico
 * σ = u λ − w λ′ − (u − w) ϖ y los episodios en que libra. Portado de Orbit Lab (engine/Resonance.kt y la vista de
 * resonancias). El resultado es una guía: una libración mucho más lenta que la corrida, o más rápida que el
 * muestreo, no se distingue de una circulación.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_RESONANCE_H
#define MC_RESONANCE_H

/* Un episodio: P/P′ = u/w, σ libró de t0 a t1 (JD) alrededor de center (°) con media amplitud amp (°). */
typedef struct { int planet, u, w; double t0, t1, center, amp; } McResonance;

/* σ en grados (0..360) para cada muestra; NaN donde no se puede (e ≥ 1). Ángulos de entrada en radianes. */
void mc_critical_angle(int n, const float *node, const float *peri, const float *m, const float *e, const float *lambda_p,
                       int u, int w, float *out);

/* Fracciones u/w cercanas a ratio = P/P′ (las de orden bajo primero); devuelve cuántas escribió (≤ max). */
int mc_near_fractions(double ratio, int max, int *u, int *w);

/* Los episodios de una partícula con un planeta (índice planet, que solo se copia al resultado). a, ap en au;
 * node, peri, m y lambda_p en radianes. Escribe hasta max episodios; devuelve cuántos. */
int mc_resonances_find(int n, const double *times, const float *a, const float *node, const float *peri, const float *m,
                       const float *ap, const float *lambda_p, int planet, McResonance *out, int max);

#endif
