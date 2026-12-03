/* Mechanica — íconos de la barra, dibujados con Cairo en 24×24 según el criterio común de la familia
 * (sculptor_icons.h): tinta casi negra, verde para correr, naranja para encuentros, azul para catálogo.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "mc_icons.h"
#include "sculptor_icons.h"

#include <math.h>

#define INK 0.1, 0.1, 0.15
#define GREEN 0.1, 0.55, 0.2
#define ORANGE 0.95, 0.5, 0.1
#define BLUE 0.2, 0.4, 0.9

static void disk(cairo_t *cr, double x, double y, double r)
{
    cairo_new_path(cr);
    cairo_arc(cr, x, y, r, 0, 2 * M_PI);
}

static void ellipse(cairo_t *cr, double cx, double cy, double rx, double ry, double rot)
{
    cairo_save(cr);
    cairo_translate(cr, cx, cy);
    cairo_rotate(cr, rot);
    cairo_scale(cr, rx, ry);
    cairo_new_path(cr);
    cairo_arc(cr, 0, 0, 1, 0, 2 * M_PI);
    cairo_restore(cr);
}

static void sun(cairo_t *cr, double x, double y, double r)
{
    cairo_set_source_rgb(cr, 0.85, 0.65, 0.2);
    disk(cr, x, y, r);
    cairo_fill(cr);
}

/* Integrar: el triángulo verde de «correr» delante de una órbita. */
static void icon_run(cairo_t *cr)
{
    cairo_set_source_rgb(cr, INK);
    cairo_set_line_width(cr, 1.1);
    ellipse(cr, 11, 12, 9.5, 5.5, -0.35);
    cairo_stroke(cr);
    cairo_set_source_rgb(cr, GREEN);
    cairo_move_to(cr, 9, 6); cairo_line_to(cr, 20, 12); cairo_line_to(cr, 9, 18); cairo_close_path(cr);
    cairo_fill(cr);
}

static void icon_pause(cairo_t *cr)
{
    cairo_set_source_rgb(cr, INK);
    cairo_rectangle(cr, 6.5, 5, 4, 14);
    cairo_rectangle(cr, 13.5, 5, 4, 14);
    cairo_fill(cr);
}

static void icon_stop(cairo_t *cr)
{
    cairo_set_source_rgb(cr, 0.75, 0.15, 0.1);
    cairo_rectangle(cr, 5.5, 5.5, 13, 13);
    cairo_fill(cr);
}

/* Resumen: una ficha con renglones. */
static void icon_summary(cairo_t *cr)
{
    cairo_set_source_rgb(cr, 0.98, 0.98, 0.96);
    cairo_rectangle(cr, 4.5, 2.5, 15, 19);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, INK);
    cairo_set_line_width(cr, 1.1);
    cairo_stroke(cr);
    cairo_set_line_width(cr, 1.2);
    for (int i = 0; i < 5; i++) {
        cairo_move_to(cr, 7, 6.5 + i * 3.3);
        cairo_line_to(cr, i == 4 ? 12 : 17, 6.5 + i * 3.3);
    }
    cairo_stroke(cr);
}

/* Gráficas: dos paneles apilados con una curva y sus clones finos. */
static void icon_plots(cairo_t *cr)
{
    cairo_set_source_rgb(cr, INK);
    cairo_set_line_width(cr, 1);
    cairo_rectangle(cr, 2.5, 2.5, 19, 12);
    cairo_rectangle(cr, 2.5, 16.5, 19, 5);
    cairo_stroke(cr);
    cairo_set_line_width(cr, 0.6);
    for (int k = -1; k <= 1; k += 2) {
        cairo_move_to(cr, 3, 10);
        for (int i = 0; i <= 18; i++) cairo_line_to(cr, 3 + i, 10 - 3 * sin(i * 0.45) - k * 0.12 * i);
    }
    cairo_stroke(cr);
    cairo_set_source_rgb(cr, BLUE);
    cairo_set_line_width(cr, 1.5);
    cairo_move_to(cr, 3, 10);
    for (int i = 0; i <= 18; i++) cairo_line_to(cr, 3 + i, 10 - 3 * sin(i * 0.45));
    cairo_move_to(cr, 3, 19.5);
    for (int i = 0; i <= 18; i++) cairo_line_to(cr, 3 + i, 19 + 1.2 * cos(i * 0.6));
    cairo_stroke(cr);
}

/* Órbitas: el Sol, la órbita de un planeta y la de un cometa excéntrica. */
static void icon_orbits(cairo_t *cr)
{
    cairo_set_source_rgb(cr, INK);
    cairo_set_line_width(cr, 1);
    disk(cr, 9, 12, 5);
    cairo_stroke(cr);
    cairo_set_source_rgb(cr, BLUE);
    cairo_set_line_width(cr, 1.3);
    ellipse(cr, 14, 12, 9.5, 5, 0.25);
    cairo_stroke(cr);
    sun(cr, 9, 12, 2.2);
    cairo_set_source_rgb(cr, INK);
    disk(cr, 4.2, 10.5, 1.5);
    cairo_fill(cr);
}

/* Resonancias: el ángulo crítico que libra alrededor de un centro, con la línea del centro punteada. */
static void icon_resonance(cairo_t *cr)
{
    cairo_set_source_rgb(cr, INK);
    cairo_set_line_width(cr, 1);
    cairo_move_to(cr, 2.5, 2); cairo_line_to(cr, 2.5, 21.5); cairo_line_to(cr, 22, 21.5);
    cairo_stroke(cr);
    double dsh[2] = { 1.5, 1.5 };
    cairo_set_dash(cr, dsh, 2, 0);
    cairo_move_to(cr, 3, 11.5); cairo_line_to(cr, 22, 11.5);
    cairo_stroke(cr);
    cairo_set_dash(cr, NULL, 0, 0);
    cairo_set_source_rgb(cr, GREEN);
    cairo_set_line_width(cr, 1.6);
    cairo_move_to(cr, 3, 11.5);
    for (int i = 0; i <= 38; i++) cairo_line_to(cr, 3 + i * 0.5, 11.5 - 6.5 * sin(i * 0.33));
    cairo_stroke(cr);
}

/* Encuentros: un planeta con su esfera de Hill y el camino del objeto que pasa cerca. */
static void icon_encounter(cairo_t *cr)
{
    cairo_set_source_rgb(cr, INK);
    cairo_set_line_width(cr, 1);
    double dsh[2] = { 1.8, 1.4 };
    cairo_set_dash(cr, dsh, 2, 0);
    disk(cr, 13, 13, 7.5);
    cairo_stroke(cr);
    cairo_set_dash(cr, NULL, 0, 0);
    disk(cr, 13, 13, 3);
    cairo_set_source_rgb(cr, 0.75, 0.6, 0.4);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, INK);
    cairo_stroke(cr);
    cairo_set_source_rgb(cr, ORANGE);
    cairo_set_line_width(cr, 1.6);
    cairo_move_to(cr, 1.5, 3);
    cairo_curve_to(cr, 9, 6, 9, 13, 8.5, 22);
    cairo_stroke(cr);
}

/* Rotante: el Sol y el planeta sobre el eje, y los puntos de Lagrange L4 y L5 como cruces. */
static void icon_rotating(cairo_t *cr)
{
    cairo_set_source_rgb(cr, INK);
    cairo_set_line_width(cr, 1);
    double dsh[2] = { 1.5, 1.5 };
    cairo_set_dash(cr, dsh, 2, 0);
    disk(cr, 10, 12, 9);
    cairo_stroke(cr);
    cairo_set_dash(cr, NULL, 0, 0);
    sun(cr, 10, 12, 2.6);
    cairo_set_source_rgb(cr, 0.75, 0.6, 0.4);
    disk(cr, 19, 12, 2);
    cairo_fill(cr);
    cairo_set_source_rgb(cr, BLUE);
    cairo_set_line_width(cr, 1.4);
    double L[2][2] = { { 14.5, 4.2 }, { 14.5, 19.8 } };
    for (int k = 0; k < 2; k++) {
        cairo_move_to(cr, L[k][0] - 2, L[k][1] - 2); cairo_line_to(cr, L[k][0] + 2, L[k][1] + 2);
        cairo_move_to(cr, L[k][0] - 2, L[k][1] + 2); cairo_line_to(cr, L[k][0] + 2, L[k][1] - 2);
    }
    cairo_stroke(cr);
}

void mc_icons_init(void)
{
    static const SculptorIcon I[] = {
        { "mc-run", icon_run }, { "mc-pause", icon_pause }, { "mc-stop", icon_stop },
        { "mc-summary", icon_summary }, { "mc-plots", icon_plots }, { "mc-orbits", icon_orbits },
        { "mc-resonance", icon_resonance }, { "mc-encounter", icon_encounter }, { "mc-rotating", icon_rotating },
    };
    sculptor_icons_add(I, (int)G_N_ELEMENTS(I));
}
