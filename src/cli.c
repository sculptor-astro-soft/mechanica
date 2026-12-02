/* Mechanica — línea de comandos sin ventana: lo mismo que la ventana, para lotes y para servidores sin pantalla.
 * Copyright (C) 2026 Sculptor Astro Soft. */
#include "cli.h"
#include "settings.h"
#include "version.h"
#include "i18n.h"
#include "../core/consts.h"
#include "../core/kepler.h"
#include "../core/presets.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const ACTIONS[] = { "--help", "-h", "--version", "--examples", "--elements", "--run", NULL };

int mc_cli_wants(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        for (int k = 0; ACTIONS[k]; k++)
            if (!strcmp(argv[i], ACTIONS[k])) return 1;
    return 0;
}

static void usage(void)
{
    printf(_("Mechanica %s — integración numérica de 2, 3 y N cuerpos\n\n"
             "Sin opciones abre la ventana. Sin ventana:\n"
             "  mechanica --examples                     los ejemplos para estudiantes\n"
             "  mechanica --elements a e i Ω ω M         estado heliocéntrico (au, au/d) desde elementos (°)\n"
             "  mechanica --run corrida.json             integra una corrida (todavía no: viene con el motor)\n"
             "  mechanica --version\n\n"
             "  --data DIR                               otra carpeta para las corridas (%s)\n"),
           MC_VERSION, mc_data_dir());
}

static int examples(void)
{
    for (int i = 0; i < MC_NPRESETS; i++) {
        const McPreset *p = &MC_PRESETS[i];
        printf("%-28s %8.0f %s  %3d %s\n  %s\n", _(p->label), p->years, _("años"), p->clones, _("clones"), _(p->about));
    }
    return 0;
}

/* El estado de unos elementos, para comprobar a mano el paso elementos → estado → elementos. */
static int elements(int argc, char **argv, int at)
{
    if (at + 6 >= argc) { fprintf(stderr, _("mechanica: --elements necesita a e i Ω ω M\n")); return 2; }
    double v[6];
    for (int k = 0; k < 6; k++) {
        char *end;
        v[k] = strtod(argv[at + 1 + k], &end);
        if (*end) { fprintf(stderr, _("mechanica: número no válido: %s\n"), argv[at + 1 + k]); return 2; }
    }
    double s[6];
    mc_state_from_elements(MC_GM_SUN, v[0], v[1], v[2] * MC_DEG, v[3] * MC_DEG, v[4] * MC_DEG, v[5] * MC_DEG, s);
    McOsc o = mc_elements(MC_GM_SUN, s);
    printf("x  %+.12f %+.12f %+.12f au\n", s[0], s[1], s[2]);
    printf("v  %+.12f %+.12f %+.12f au/d\n", s[3], s[4], s[5]);
    printf("q %.9f au  Q %.9f au  T_J %.4f\n", o.q, mc_aphelion(&o), mc_tisserand(o.a, o.e, o.i, 5.2026));
    if (o.a > 0) printf(_("período %.3f días (%.4f años)\n"), mc_period(MC_GM_SUN, o.a), mc_period(MC_GM_SUN, o.a) / MC_YEAR_D);
    return 0;
}

int mc_cli_run(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--help") || !strcmp(a, "-h")) { usage(); return 0; }
        if (!strcmp(a, "--version")) { printf("Mechanica %s\n", MC_VERSION); return 0; }
        if (!strcmp(a, "--examples")) return examples();
        if (!strcmp(a, "--elements")) return elements(argc, argv, i);
        if (!strcmp(a, "--run")) {
            fprintf(stderr, _("mechanica: el integrador todavía no está en esta versión (se porta de Orbit Lab).\n"));
            return 2;
        }
    }
    usage();
    return 2;
}
