/* Mechanica — una gráfica contra el tiempo (Plot.kt de Orbit Lab) y las páginas de las vistas.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_PLOT_H
#define MC_PLOT_H

#include <gtk/gtk.h>
#include "views.h"

typedef struct {
    const float *y;
    int n;
    double rgb[3], alpha, width;
    int dots;   /* ángulos que dan la vuelta: puntos, no líneas */
} PlotSeries;

#define PLOT_LEFT 74    /* el nombre vertical y los números del eje y */
#define PLOT_RIGHT 10

/* Dibuja las series en el rectángulo (ox, oy, w, h) para los años x0…x1 (years: el año de cada muestra). */
void plot_draw(cairo_t *cr, double ox, double oy, double w, double h, const double *years, int n, const PlotSeries *s,
               int ns, const char *title, double x0, double x1, int xlabels);

GtkWidget *plotview_build(Views *v);
void plotview_set_run(Views *v);
GtkWidget *orbitview_build(Views *v);
void orbitview_set_run(Views *v);
void orbitview_stop(Views *v);
GtkWidget *rotview_build(Views *v);
void rotview_set_run(Views *v);
void rotview_stop(Views *v);
GtkWidget *resview_build(Views *v);
void resview_set_run(Views *v);
GtkWidget *encview_build(Views *v);
void encview_set_run(Views *v);

/* Para la órbita de un cuerpo: puntos (heliocéntricos, au) a lo largo de la órbita; la hipérbola solo hasta r_max. */
int orbit_points(double a, double e, double i, double node, double peri, double r_max, int n, double (*out)[3]);
void orbit_position(double a, double e, double i, double node, double peri, double m, double out[3]);

#endif
