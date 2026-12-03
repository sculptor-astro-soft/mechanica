/* Mechanica — preferencias (~/.config/mechanica/desktop.ini) y carpeta de los datos del programa.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_SETTINGS_H
#define MC_SETTINGS_H

#include "../core/consts.h"

typedef struct {
    int    splash;          /* mostrar la presentación al iniciar */
    int    classic_theme;   /* tema «Clásico Unix» */
    int    group_by;        /* corridas: 0 objeto, 1 familia, 2 fecha */
    /* lo último que se usó en «Corrida nueva» */
    int    clones_on, nclones;
    double years;
    int    backward;
    unsigned perturbers;    /* bits: 1 << MC_MERCURY … 1 << MC_NEPTUNE */
    int    moon_apart;      /* la Tierra y la Luna por separado (si no, su baricentro) */
    int    threads;         /* 0: todos los procesadores */
    int    problem;         /* 0: 2 cuerpos, 1: 3 cuerpos, 2: N cuerpos */
    int    planet3;         /* McBodyId del planeta del problema de 3 cuerpos */
    int    circular3;
    int    use_ng;          /* fuerzas no gravitacionales del JPL */
    int    horizons;        /* los planetas del comienzo desde Horizons */
    double every_days;      /* cada cuánto guardar; 0 = el propuesto (diez pasos) */
    double step_days;       /* paso del integrador; 0 = el máximo admitido */
    unsigned fields;        /* MC_OUT_* */
    int    format;          /* McFormat */
    int    energy, planet_elements;
    double hill_factor;     /* encuentros: a menos de tantos radios de Hill (3) */
    double r_max;           /* eyección: más allá de tantas ua del Sol (1000) */
} Settings;

#define MC_CLONES_MAX 100

void settings_default(Settings *s);
void settings_load(Settings *s);
void settings_save(const Settings *s);

/* Carpeta de los datos del programa (data/fonts, data/themes): $MECHANICA_SHARE, junto al ejecutable
 * (data/, ../data, ../share/mechanica; por /proc/self/exe en Linux y /proc/curproc/exe en los BSD) o DATADIR. */
const char *app_datadir(void);
/* Carpeta de las corridas: ~/.local/share/mechanica (o la de --data). */
const char *mc_data_dir(void);
void mc_set_data_dir(const char *dir);

#endif
