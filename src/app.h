/* Mechanica — ventana principal.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_APP_H
#define MC_APP_H

#include <gtk/gtk.h>
#include "settings.h"
#include "../core/json.h"
#include "../core/orbit.h"
#include "views.h"

/* Las vistas del centro, en el orden de las pestañas (teclas 1–6): las páginas de views.h. Rotante solo en 3 cuerpos,
 * Resonancias solo en N cuerpos, Encuentros en 3 y N cuerpos. */
#define VIEW_N PAGE_N

/* Los planetas que se eligen como perturbadores, del Sol hacia afuera. */
#define MC_NPLANETS 8
extern const int MC_PLANET_IDS[MC_NPLANETS];

typedef struct {
    GtkWidget *win, *menubar, *toolbar, *statusbar, *info_label;
    GtkWidget *left_box, *paned_l, *paned_r, *left_nb, *center_nb, *right_scroll, *bottom;
    GtkWidget *summary_area;
    Views views;
    /* izquierda */
    GtkWidget *runs_view, *group_combo, *objects_view, *search_entry;
    GtkTreeStore *runs, *objects;
    /* derecha: corrida nueva */
    GtkWidget *title_entry, *prob_radio[3];
    GtkWidget *objs_view, *obj_entry, *add_button, *del_button;
    GtkListStore *objs;
    GtkWidget *clones_check, *clones_spin, *ng_check;
    GtkWidget *pert2_label, *pert3_box, *p3_radio[MC_NPLANETS], *circ_check, *pertn_box, *pert[MC_NPLANETS], *moon_check,
              *horizons_check;
    GtkWidget *years_spin, *years_label, *fwd_radio, *back_radio, *start_entry, *integ_combo, *threads_spin;
    GtkWidget *step_spin, *step_max, *hill_spin, *rmax_spin;
    GtkWidget *every_spin, *every_auto, *elem_combo, *f_check[3], *format_combo, *energy_check, *size_label;
    GtkWidget *run_button;
    double rec_step, def_every;   /* el paso máximo y el intervalo propuesto para lo que hay en el panel */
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
    GtkWidget *runs_menu;
    char   menu_dir[1024];
} App;

/* dialogs.c */
void mc_message(App *a, GtkMessageType t, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
void mc_prefs_dialog(App *a);
void mc_keys_dialog(App *a);
void mc_help_dialog(App *a);
void mc_about_dialog(App *a);
void mc_refs_dialog(App *a);              /* refs.c */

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
void rp_fetch(App *a, const char *query);               /* bajar un objeto del JPL y agregarlo */
void rp_add_object(App *a, const McSbdbObject *o);      /* agregar uno ya armado (del catálogo, sin covarianza) */
void rp_delete_run(App *a, const char *dir);            /* con confirmación */
void rp_runs_connect(App *a);                           /* clic derecho y Supr en «Corridas» */

/* app.c: mostrar las pestañas que corresponden a la corrida elegida */
void app_show_pages(App *a);

/* cpugraph.c */
GtkWidget *cpugraph_new(void);
void rp_quit(App *a);                 /* al cerrar: la corrida en curso sigue sola */

#endif
