/* Mechanica — IAS15 (Rein & Spiegel 2015, MNRAS 446, 1424): Gauss–Radau de orden 15 con predictor–corrector
 * (Everhart 1985) y paso adaptativo. Escrito desde el artículo; portado de Orbit Lab (engine/Ias15.kt).
 *
 * La fuerza en el paso es F(τ) = a₀ + Σ bₖ τᵏ (k = 1..7, τ = (t − t₀)/dt en 0..1); las posiciones y velocidades
 * dentro de un paso terminado salen del mismo polinomio (mc_ias_dense_x/v): es la «salida densa» que leen las
 * partículas. Anda hacia adelante y hacia atrás (dt < 0). El tiempo es una suma compensada t + t_lo.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_IAS15_H
#define MC_IAS15_H

/* Aceleraciones de todos los grados de libertad en el tiempo t + off (días) para x, v (au, au/d), en a (au/d²).
 * El tiempo viene en dos partes para no perder un desplazamiento chico dentro de un paso contra un tiempo grande. */
typedef void (*McForce)(void *ctx, double t, double off, const double *x, const double *v, double *a);

typedef struct {
    int n3;
    McForce force;
    void *ctx;
    double epsilon;           /* tolerancia (1e-9) */
    double t, t_lo;           /* tiempo, suma compensada */
    double dt;                /* próximo paso a intentar (con signo) */
    double min_dt, max_dt;
    double *x, *v;
    /* el último paso terminado: lo que lee la salida densa */
    double last_t0, last_t0_lo, last_dt;
    double *x0, *v0, *a0;
    double *b[7];
    /* trabajo */
    double *g[7], *b_old[7], *xs, *vs, *f, *tmp;
    int started;
    double last_done;
    long force_calls, steps;
} McIas15;

McIas15 *mc_ias_new(int n3, McForce force, void *ctx, double epsilon);
void mc_ias_free(McIas15 *s);
void mc_ias_init(McIas15 *s, double t0, const double *x, const double *v, double dt0);
/* Un paso. Con limit finito el paso tomado es |h| ≤ |limit| (para caer justo en un tiempo; su signo manda la
 * dirección). Devuelve el paso tomado. */
double mc_ias_step(McIas15 *s, double limit);
static inline double mc_ias_time(const McIas15 *s) { return s->t + s->t_lo; }

/* Fracción del último paso en el tiempo time + off. */
double mc_ias_fraction(const McIas15 *s, double time, double off);
/* Posición y velocidad del grado de libertad j en la fracción u (0..1) del último paso. */
double mc_ias_dense_x(const McIas15 *s, double u, int j);
double mc_ias_dense_v(const McIas15 *s, double u, int j);

/* Lo mismo para un paso guardado (x0, v0, a0, b[7] de n3 valores cada uno). */
static inline double mc_poly_x(double x0, double v0, double a0, const double b[7], double h, double u)
{
    return x0 + u * h * v0 + u * u * h * h * (a0 / 2 + u * (b[0] / 6 + u * (b[1] / 12 + u * (b[2] / 20 + u * (b[3] / 30 +
           u * (b[4] / 42 + u * (b[5] / 56 + u * b[6] / 72)))))));
}
static inline double mc_poly_v(double v0, double a0, const double b[7], double h, double u)
{
    return v0 + u * h * (a0 + u * (b[0] / 2 + u * (b[1] / 3 + u * (b[2] / 4 + u * (b[3] / 5 + u * (b[4] / 6 +
           u * (b[5] / 7 + u * b[6] / 8)))))));
}

#endif
