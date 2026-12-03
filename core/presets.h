/* Mechanica — ejemplos para estudiantes (de Orbit Lab, app/Presets.kt): qué buscar en la base del JPL y una
 * corrida razonable. La órbita se baja siempre del JPL, con su covarianza; nunca se escribe acá.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_PRESETS_H
#define MC_PRESETS_H

typedef struct {
    const char *query;      /* lo que se le pide al SBDB: "99942", "1P", "2024 YR4" */
    const char *label;      /* "Apophis" */
    const char *about;      /* en español, con N_() */
    double years;
    unsigned planets;       /* bits de McBodyId */
    int moon;               /* la Luna como cuerpo aparte */
    int clones;
    double ng_years;        /* años con fuerzas no gravitacionales; NAN = toda la corrida */
} McPreset;

extern const McPreset MC_PRESETS[];
extern const int MC_NPRESETS;

#endif
