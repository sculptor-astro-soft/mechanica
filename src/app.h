/* Mechanica — ventana principal.
 * Copyright (C) 2026 Sculptor Astro Soft. */
#ifndef MC_APP_H
#define MC_APP_H

#include <gtk/gtk.h>
#include "settings.h"
#include "../core/json.h"
#include "../core/orbit.h"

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
    GtkWidget *prob_radio[3], *planet3_combo, *circ_check, *pert_box;
    GtkWidget *objs_view, *obj_entry, *add_button, *del_button;
    GtkListStore *objs;
    GtkWidget *clones_check, *clones_spin, *lov_check, *pert[MC_NPLANETS], *moon_check, *horizons_check;
    GtkWidget *years_spin, *fwd_radio, *back_radio, *start_entry, *integ_combo, *ng_check, *threads_spin;
    GtkWidget *step_spin, *step_label;
    GtkWidget *every_spin, *f_check[5], *format_combo, *energy_check, *plel_check, *size_label;
    GtkWidget *run_button;
    /* abajo: avance */
    GtkWidget *progress, *progress_label, *pause_button, *stop_button;
    GtkActionGroup *actions;
    GtkUIManager *ui;

    Settings st;
    GArray *sbdb;            /* McSbdbObject: los objetos de la corrida nueva */
    int    fetching;         /* bajando del JPL */
    int    preset;           /* ejemplo elegido, −1 ninguno */
    int    view;
    int    full;
    int    filling;          /* llenando controles: no reaccionar a sus señales */
    char   rc_default[8][512];
    int    n_rc_default;
    /* la corrida en curso (un proceso aparte: mechanica --run) */
    GPid   child;
    int    child_paused;
    guint  timer;
    char   run_dir[1024];
    /* la corrida elegida en «Corridas» */
    char   sel_dir[1024];
    JVal  *sel_summary, *sel_run;
} App;

/* dialogs.c */
void mc_message(App *a, GtkMessageType t, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
void mc_prefs_dialog(App *a);
void mc_keys_dialog(App *a);
void mc_about_dialog(App *a);

/* app.c */
void app_apply_theme(App *a);
void app_status(App *a, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void app_redraw(App *a);
GtkWidget *app_frame(const char *title, GtkWidget *child);
GtkWidget *app_small_label(const char *markup);

/* runpanel.c: la corrida nueva, lanzarla y seguirla, y la lista de corridas */
void rp_build_right(App *a);
void rp_build_bottom(App *a);
void rp_fill(App *a);                 /* los controles desde las preferencias */
void rp_store(App *a);                /* las preferencias desde los controles */
void rp_use_preset(App *a, int k);
void rp_start(App *a);
void rp_pause(App *a);
void rp_stop(App *a);
void rp_fill_runs(App *a);
void rp_select_run(App *a, const char *dir);
void rp_quit(App *a);                 /* al cerrar: la corrida en curso sigue sola */

#endif
