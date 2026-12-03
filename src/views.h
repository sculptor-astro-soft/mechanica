/* Mechanica — las vistas de los resultados de una corrida: Gráficas, Órbitas, Rotante (3 cuerpos), Resonancias
 * (N cuerpos) y Encuentros. Portadas de Orbit Lab (Plot.kt, OrbitView.kt, RotatingView.kt, R3.kt, ResonanceView.kt,
 * ResultScreen.kt).
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_VIEWS_H
#define MC_VIEWS_H

#include <gtk/gtk.h>
#include "rundata.h"

/* El problema restringido leído de una corrida de 3 cuerpos: el Sol, el planeta y el objeto en el sistema rotante. */
typedef struct {
    int planet;            /* índice en RunData.pl */
    double gms, gmp, mu, ap, n;
    double lx[5], ly[5], cl[5];   /* L1…L5 (adimensionales) y C en cada uno */
} R3;

int r3_init(R3 *r3, const RunData *r);
/* El objeto en el sistema rotante en la muestra k: x y z (au), vx vy vz, C_J (adimensional), T_P. 0 si no existe. */
int r3_rotating(const R3 *r3, const RunData *r, const RdParticle *p, int k, double out[8]);
double r3_omega(const R3 *r3, double x, double y);

typedef struct Views Views;

/* Las páginas, en el orden de las pestañas. */
enum { PAGE_SUMMARY, PAGE_PLOTS, PAGE_ORBITS, PAGE_ROTATING, PAGE_RESONANCES, PAGE_ENCOUNTERS, PAGE_N };

struct Views {
    GtkWidget *page[PAGE_N];
    RunData *run;
    /* Gráficas */
    GtkWidget *plot_area, *plot_obj, *plot_kind, *plot_range_label;
    double x0, x1, full0, full1;   /* años visibles y todo el intervalo */
    int plot_only;                 /* −1 todos */
    int plot_comet;
    double drag_x;
    int dragging;
    /* Órbitas */
    GtkWidget *orb_area, *orb_scale, *orb_play, *orb_obj;
    int orb_playing, orb_only, orb_setting;
    double orb_t, orb_t0, orb_t1, orb_speed;   /* JD que se muestra, el intervalo con datos y días por cuadro */
    GtkWidget *orb_speed_label;
    double yaw, pitch, zoom, rx, ry;
    int orb_drag;
    guint orb_timer;
    McBodyId orb_highlight;
    /* Rotante */
    GtkWidget *rot_area, *rot_scale, *rot_play, *rot_obj, *rot_info;
    R3 r3;
    int r3_ok, rot_k, rot_playing, rot_obj_k;
    double rot_zoom;
    guint rot_timer;
    float *rx_, *ry_, *rc_, *rtp_;
    int rn;
    /* la grilla de las curvas de velocidad cero, guardada mientras no cambian C ni la escala */
    double zvc_c, zvc_half;
    int zvc_n;
    unsigned char *zvc_forbidden;
    float *zvc_seg;
    int zvc_nseg;
    /* Resonancias */
    GtkWidget *res_sigma, *res_phase, *res_obj, *res_planet, *res_frac, *res_plane, *res_info;
    int res_obj_k, res_planet_k, res_u, res_w, res_plane_k;
    int nfrac, fu[8], fw[8];
    /* Encuentros */
    GtkWidget *enc_view, *enc_area, *enc_info;
    GtkListStore *enc_store;
    int enc_sel;
};

/* Las páginas (menos el resumen, que es de app.c). */
void views_build(Views *v);
/* Cambia la corrida que se muestra (NULL: ninguna); se queda con r. */
void views_set_run(Views *v, RunData *r);
/* La página es para este problema: 2 cuerpos (Resumen, Gráficas, Órbitas), 3 cuerpos (+ Rotante, Encuentros),
 * N cuerpos (+ Resonancias, Encuentros). Sin corrida, todas. */
int views_page_applies(const Views *v, int page);
/* Abre Órbitas en el JD dado, resaltando un planeta. */
void views_orbits_at(Views *v, double jd, McBodyId highlight, int object);
void views_stop(Views *v);

/* catalog.c: el fondo de los planos de elementos (belt.bin) y el catálogo del MPC */
typedef struct { char name[16]; int nx, ny; float x0, x1, y0, y1; unsigned short *d; cairo_surface_t *img; } BeltGrid;
typedef struct { char name[16]; int n; float x0, x1; int *d; } BeltHist;
typedef struct { char name[16]; int n; float *p; } BeltPoints;
typedef struct {
    int ngrid, nhist, npts;
    BeltGrid *grid;
    BeltHist *hist;
    BeltPoints *pts;
} Belt;
const Belt *belt_get(void);
const BeltGrid *belt_grid(const Belt *b, const char *name);
const BeltHist *belt_hist(const Belt *b, const char *name);
const BeltPoints *belt_points(const Belt *b, const char *name);

typedef struct {
    char cls[4], name[64], query[48];
    double epoch, q, e, tp, node, peri, i, h;
} CatEntry;
/* El catálogo del MPC por familias (data/catalog/mpc.txt.gz): NULL si no está. *n cuántas; *source su fecha. */
const CatEntry *catalog_get(int *n, const char **source);
int catalog_is_comet(const char *cls);
const char *catalog_class_label(const char *cls);   /* traducido */
extern const char *const CATALOG_CLASSES[12];

#endif
