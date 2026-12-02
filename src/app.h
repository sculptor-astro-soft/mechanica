/* Mechanica — ventana principal.
 * Copyright (C) 2026 Sculptor Astro Soft. */
#ifndef MC_APP_H
#define MC_APP_H

#include <gtk/gtk.h>
#include "settings.h"

/* Las vistas del centro, en el orden de las pestañas (teclas 1–5). */
enum { VIEW_SUMMARY, VIEW_PLOTS, VIEW_ORBITS, VIEW_RESONANCES, VIEW_ENCOUNTERS, VIEW_N };

/* Los planetas que se eligen como perturbadores, del Sol hacia afuera. */
#define MC_NPLANETS 8
extern const int MC_PLANET_IDS[MC_NPLANETS];

typedef struct {
    GtkWidget *win, *menubar, *toolbar, *statusbar, *info_label;
    GtkWidget *paned_l, *paned_r, *left_nb, *center_nb, *right_scroll, *bottom;
    GtkWidget *areas[VIEW_N];
    /* izquierda */
    GtkWidget *runs_view, *group_combo, *objects_view, *search_entry;
    GtkTreeStore *runs, *objects;
    /* derecha: corrida nueva */
    GtkWidget *obj_label, *clones_check, *clones_spin, *pert[MC_NPLANETS], *moon_check;
    GtkWidget *years_spin, *fwd_radio, *back_radio, *integ_combo, *ng_check, *threads_spin, *estimate_label;
    GtkWidget *run_button;
    /* abajo: avance */
    GtkWidget *progress, *progress_label, *pause_button, *stop_button;
    GtkActionGroup *actions;
    GtkUIManager *ui;

    Settings st;
    int    preset;          /* ejemplo elegido, −1 ninguno */
    int    view;
    int    full;
    int    filling;         /* llenando controles: no reaccionar a sus señales */
    char   rc_default[8][512];
    int    n_rc_default;
} App;

/* dialogs.c */
void mc_message(App *a, GtkMessageType t, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
void mc_prefs_dialog(App *a);
void mc_keys_dialog(App *a);
void mc_about_dialog(App *a);

/* app.c */
void app_apply_theme(App *a);

#endif
