/* Mechanica — preferencias y carpeta de los datos del programa.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "settings.h"
#include "../core/run.h"

#include <glib.h>
#include <glib/gstdio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../core/sas_compat.h"

#ifndef DATADIR
#define DATADIR "/usr/local/share/mechanica"
#endif

#define ALL_PLANETS ((1u << MC_MERCURY) | (1u << MC_VENUS) | (1u << MC_EARTH) | (1u << MC_MARS) | \
                     (1u << MC_JUPITER) | (1u << MC_SATURN) | (1u << MC_URANUS) | (1u << MC_NEPTUNE))

void settings_default(Settings *s)
{
    memset(s, 0, sizeof *s);
    s->splash = 1;
    s->clones_on = 1;
    s->nclones = 20;
    s->years = 100;
    s->perturbers = ALL_PLANETS;
    s->problem = 2;
    s->planet3 = MC_JUPITER;
    s->circular3 = 1;
    s->use_ng = 1;
    s->fields = MC_OUT_DEFAULT;
    s->format = MC_FORMAT_CSV;
    s->energy = 1;
    s->planet_elements = 1;
    s->hill_factor = 3;
    s->r_max = 1000;
}

static char *ini_path(void)
{
    return g_build_filename(g_get_user_config_dir(), "mechanica", "desktop.ini", NULL);
}

static int geti(GKeyFile *k, const char *g, const char *key, int def)
{
    GError *e = NULL;
    int v = g_key_file_get_integer(k, g, key, &e);
    if (e) { g_error_free(e); return def; }
    return v;
}

static double getd(GKeyFile *k, const char *g, const char *key, double def)
{
    GError *e = NULL;
    double v = g_key_file_get_double(k, g, key, &e);
    if (e) { g_error_free(e); return def; }
    return v;
}

void settings_load(Settings *s)
{
    settings_default(s);
    char *p = ini_path();
    GKeyFile *k = g_key_file_new();
    if (g_key_file_load_from_file(k, p, G_KEY_FILE_NONE, NULL)) {
        s->splash = geti(k, "app", "splash", s->splash);
        s->classic_theme = geti(k, "app", "theme", s->classic_theme);
        s->group_by = geti(k, "app", "group_by", s->group_by);
        s->clones_on = geti(k, "run", "clones_on", s->clones_on);
        s->nclones = geti(k, "run", "clones", s->nclones);
        s->years = getd(k, "run", "years", s->years);
        s->backward = geti(k, "run", "backward", s->backward);
        s->perturbers = (unsigned)geti(k, "run", "perturbers", (int)s->perturbers);
        s->moon_apart = geti(k, "run", "moon_apart", s->moon_apart);
        s->threads = geti(k, "run", "threads", s->threads);
        s->problem = geti(k, "run", "problem", s->problem);
        s->planet3 = geti(k, "run", "planet3", s->planet3);
        s->circular3 = geti(k, "run", "circular3", s->circular3);
        s->use_ng = geti(k, "run", "nongrav", s->use_ng);
        s->horizons = geti(k, "run", "horizons", s->horizons);
        s->every_days = getd(k, "output", "every_days", s->every_days);
        s->step_days = getd(k, "run", "step_days", s->step_days);
        s->hill_factor = getd(k, "run", "hill_factor", s->hill_factor);
        s->r_max = getd(k, "run", "r_max_au", s->r_max);
        s->fields = (unsigned)geti(k, "output", "fields", (int)s->fields);
        s->format = geti(k, "output", "format", s->format);
        s->energy = geti(k, "output", "energy", s->energy);
        s->planet_elements = geti(k, "output", "planets", s->planet_elements);
    }
    if (s->problem < 0 || s->problem > 2) s->problem = 2;
    if (s->planet3 <= MC_SUN || s->planet3 >= MC_NBODIES || s->planet3 == MC_MOON || s->planet3 == MC_EMB) s->planet3 = MC_JUPITER;
    if (s->format < 0 || s->format > 2) s->format = 0;
    if (!(s->every_days >= 0)) s->every_days = 0;
    if (!(s->step_days >= 0)) s->step_days = 0;
    if (!(s->hill_factor >= 0.5 && s->hill_factor <= 20)) s->hill_factor = 3;
    if (!(s->r_max >= 10 && s->r_max <= 1e6)) s->r_max = 1000;
    if (s->nclones < 0) s->nclones = 0;
    if (s->nclones > MC_CLONES_MAX) s->nclones = MC_CLONES_MAX;
    if (!(s->years > 0)) s->years = 100;
    g_key_file_free(k);
    g_free(p);
}

void settings_save(const Settings *s)
{
    char *p = ini_path(), *dir = g_path_get_dirname(p);
    g_mkdir_with_parents(dir, 0755);
    GKeyFile *k = g_key_file_new();
    g_key_file_set_integer(k, "app", "splash", s->splash);
    g_key_file_set_integer(k, "app", "theme", s->classic_theme);
    g_key_file_set_integer(k, "app", "group_by", s->group_by);
    g_key_file_set_integer(k, "run", "clones_on", s->clones_on);
    g_key_file_set_integer(k, "run", "clones", s->nclones);
    g_key_file_set_double(k, "run", "years", s->years);
    g_key_file_set_integer(k, "run", "backward", s->backward);
    g_key_file_set_integer(k, "run", "perturbers", (int)s->perturbers);
    g_key_file_set_integer(k, "run", "moon_apart", s->moon_apart);
    g_key_file_set_integer(k, "run", "threads", s->threads);
    g_key_file_set_integer(k, "run", "problem", s->problem);
    g_key_file_set_integer(k, "run", "planet3", s->planet3);
    g_key_file_set_integer(k, "run", "circular3", s->circular3);
    g_key_file_set_integer(k, "run", "nongrav", s->use_ng);
    g_key_file_set_integer(k, "run", "horizons", s->horizons);
    g_key_file_set_double(k, "output", "every_days", s->every_days);
    g_key_file_set_double(k, "run", "step_days", s->step_days);
    g_key_file_set_double(k, "run", "hill_factor", s->hill_factor);
    g_key_file_set_double(k, "run", "r_max_au", s->r_max);
    g_key_file_set_integer(k, "output", "fields", (int)s->fields);
    g_key_file_set_integer(k, "output", "format", s->format);
    g_key_file_set_integer(k, "output", "energy", s->energy);
    g_key_file_set_integer(k, "output", "planets", s->planet_elements);
    gsize n;
    char *data = g_key_file_to_data(k, &n, NULL);
    if (data) g_file_set_contents(p, data, (gssize)n, NULL);
    g_free(data);
    g_key_file_free(k);
    g_free(dir);
    g_free(p);
}

static int has_data(const char *dir)
{
    char p[1200];
    struct stat st;
    snprintf(p, sizeof p, "%s/themes/classic.gtkrc", dir);
    return stat(p, &st) == 0;
}

const char *app_datadir(void)
{
    static char dir[1024];
    if (dir[0]) return dir;
    const char *env = getenv("MECHANICA_SHARE");
    if (env && has_data(env)) { snprintf(dir, sizeof dir, "%s", env); return dir; }
    char exe[1024];
#ifdef _WIN32
    ssize_t n = -1;                     /* Windows: share\mechanica junto a bin\, abajo */
#else
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n <= 0) n = readlink("/proc/curproc/exe", exe, sizeof exe - 1);
#endif
    if (n > 0) {
        exe[n] = 0;
        char *d = g_path_get_dirname(exe);
        const char *rel[] = { "data", "../data", "../share/mechanica" };
        for (int i = 0; i < 3; i++) {
            char *c = g_build_filename(d, rel[i], NULL);
            if (has_data(c)) {
                char *r = realpath(c, NULL);
                snprintf(dir, sizeof dir, "%s", r ? r : c);
                free(r);
                g_free(c);
                g_free(d);
                return dir;
            }
            g_free(c);
        }
        g_free(d);
    }
    if (has_data("data")) { snprintf(dir, sizeof dir, "data"); return dir; }
    char top[400];                      /* Windows: …\share\mechanica, junto a bin\ */
    if (sas_prog_dir(top, sizeof top)) snprintf(dir, sizeof dir, "%s\\share\\mechanica", top);
    else snprintf(dir, sizeof dir, "%s", DATADIR);
    return dir;
}

static char data_dir[1024];

void mc_set_data_dir(const char *dir) { snprintf(data_dir, sizeof data_dir, "%s", dir); }

const char *mc_data_dir(void)
{
    if (!data_dir[0]) {
        char *d = g_build_filename(g_get_user_data_dir(), "mechanica", NULL);
        snprintf(data_dir, sizeof data_dir, "%s", d);
        g_free(d);
    }
    return data_dir;
}
