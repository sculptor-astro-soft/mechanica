/* Mechanica — lo común al dibujo de las vistas: colores, texto con Pango, ejes con números redondos.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_DRAW_H
#define MC_DRAW_H

#include <cairo.h>

/* Los colores de las vistas: fondo azul noche, tinta clara, dorado de la familia. */
extern const double DR_BG[3], DR_INK[3], DR_DIM[3], DR_GRID[3], DR_GOLD[3], DR_CYAN[3], DR_ORANGE[3], DR_BLUE[3];

void dr_rgb(cairo_t *cr, const double c[3], double alpha);
/* El color del objeto k (como en Orbit Lab). */
void dr_object(cairo_t *cr, int k, double alpha);
void dr_object_rgb(int k, double out[3]);

/* Texto con marcado de Pango (<sub>, <b>…) en x, y; align 0 izquierda, 1 centro, 2 derecha (y la línea de base
 * aproximada en y). Devuelve el ancho. */
double dr_text(cairo_t *cr, const char *font, const char *markup, double x, double y, int align);
double dr_text_width(cairo_t *cr, const char *font, const char *markup);

/* Un paso «redondo» (1, 2, 5 × 10^k) para unas n divisiones de range. */
double dr_nice(double range, int n);
/* Un número con los decimales que pide el paso. */
void dr_fmt(double v, double step, char *out, int len);
/* Años: «1 Ma», «250 ka», «1000 a», «2,5 a» (para la duración de una corrida). */
void dr_span_years(double years, char *out, int len);
/* Una etiqueta de año para un eje (año con signo; en miles o millones si es muy grande). */
void dr_year_label(double y, double step, char *out, int len);

#endif
