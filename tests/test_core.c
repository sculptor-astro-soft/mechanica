/* Mechanica — pruebas del núcleo (sin GTK): make test.
 * Las pruebas de Orbit Lab (engine/src/test) se van sumando a medida que se porta el motor.
 * Copyright (C) 2026 Sculptor Astro Soft. */
#include "../core/consts.h"
#include "../core/kepler.h"

#include <math.h>
#include <stdio.h>

static int fails, checks;

static void near(const char *what, double got, double want, double tol)
{
    checks++;
    if (!(fabs(got - want) <= tol)) {
        fails++;
        printf("FALLA %s: %.15g (se esperaba %.15g ± %g)\n", what, got, want, tol);
    }
}

/* Elementos → estado → elementos, para elipses e hipérbolas (EngineTest.elementsRoundTrip). */
static void elements_round_trip(void)
{
    double gm = MC_GM_SUN;
    double cases[][2] = { { 0.0167, 0.983 }, { 0.5, 1.0 }, { 0.967, 0.586 }, { 1.2, 0.25 }, { 3.0, 1.4 } };
    for (int k = 0; k < 5; k++) {
        double e = cases[k][0], q = cases[k][1], s[6];
        char w[64];
        mc_state_from_cometary(gm, q, e, 0.4, 1.1, 2.2, 0.0, 321.0, s);
        McOsc o = mc_elements(gm, s);
        snprintf(w, sizeof w, "q (e=%g)", e); near(w, o.q, q, 1e-12);
        snprintf(w, sizeof w, "e (e=%g)", e); near(w, o.e, e, 1e-12);
        snprintf(w, sizeof w, "i (e=%g)", e); near(w, o.i, 0.4, 1e-12);
        snprintf(w, sizeof w, "nodo (e=%g)", e); near(w, o.node, 1.1, 1e-11);
        snprintf(w, sizeof w, "peri (e=%g)", e); near(w, o.peri, 2.2, 1e-10);
    }
    /* la anomalía media vuelve igual */
    double s[6];
    mc_state_from_elements(gm, 2.5, 0.3, 0.2, 0.7, 1.9, 4.0, s);
    McOsc o = mc_elements(gm, s);
    near("a (clásicos)", o.a, 2.5, 1e-12);
    near("M (clásicos)", o.m, 4.0, 1e-10);
    printf("ELEM ida y vuelta: ok\n");
}

/* Kepler con e alta y M cerca de 0 y de π. */
static void kepler_equation(void)
{
    double es[] = { 0.0, 0.1, 0.5, 0.9, 0.99, 0.999 };
    double ms[] = { -3.1, -1e-6, 1e-6, 0.05, 1.0, 3.14159, 10.0 };
    for (int i = 0; i < 6; i++)
        for (int j = 0; j < 7; j++) {
            double E = mc_eccentric(ms[j], es[i]);
            near("E − e sin E = M", E - es[i] * sin(E), ms[j], 1e-12);
        }
    double H = mc_hyperbolic(5.0, 1.5);
    near("e sinh H − H = M", 1.5 * sinh(H) - H, 5.0, 1e-12);
    printf("KEPLER: ok\n");
}

/* Tisserand: un cometa de la familia de Júpiter (67P) da 2 < T_J < 3; la órbita de Júpiter misma da 3. */
static void tisserand(void)
{
    near("T_J de Júpiter", mc_tisserand(5.2026, 0.0, 0.0, 5.2026), 3.0, 1e-12);
    double t67p = mc_tisserand(3.46, 0.64, 7.04 * MC_DEG, 5.2026);
    checks++;
    if (!(t67p > 2.6 && t67p < 2.9)) { fails++; printf("FALLA T_J de 67P: %g\n", t67p); }
    near("período de 1 au", mc_period(MC_GM_SUN, 1.0), 365.2569, 2e-3);
    printf("TISSERAND: ok\n");
}

int main(void)
{
    elements_round_trip();
    kepler_equation();
    tisserand();
    printf("%d comprobaciones, %d fallas\n", checks, fails);
    return fails ? 1 : 0;
}
