/* Mechanica — ayudas de dibujo. Ver draw.h.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "draw.h"

#include <math.h>
#include <pango/pangocairo.h>
#include <stdio.h>

const double DR_BG[3] = { 0.043, 0.071, 0.125 };
const double DR_INK[3] = { 0.92, 0.92, 0.90 };
const double DR_DIM[3] = { 0.55, 0.58, 0.65 };
const double DR_GRID[3] = { 0.22, 0.27, 0.36 };
const double DR_GOLD[3] = { 0.851, 0.690, 0.329 };
const double DR_CYAN[3] = { 0.373, 0.827, 0.878 };
const double DR_ORANGE[3] = { 0.690, 0.439, 0.227 };
const double DR_BLUE[3] = { 0.435, 0.573, 0.878 };

static const unsigned PALETTE[6] = { 0xFFD978, 0x7FD4FF, 0xFF8FB1, 0x9BE39B, 0xC6A2FF, 0xFFB070 };

void dr_rgb(cairo_t *cr, const double c[3], double alpha) { cairo_set_source_rgba(cr, c[0], c[1], c[2], alpha); }

void dr_object_rgb(int k, double out[3])
{
    unsigned c = PALETTE[(k % 6 + 6) % 6];
    out[0] = ((c >> 16) & 255) / 255.0; out[1] = ((c >> 8) & 255) / 255.0; out[2] = (c & 255) / 255.0;
}

void dr_object(cairo_t *cr, int k, double alpha)
{
    double c[3];
    dr_object_rgb(k, c);
    dr_rgb(cr, c, alpha);
}

static PangoLayout *layout(cairo_t *cr, const char *font, const char *markup)
{
    PangoLayout *ly = pango_cairo_create_layout(cr);
    PangoFontDescription *fd = pango_font_description_from_string(font);
    pango_layout_set_font_description(ly, fd);
    pango_font_description_free(fd);
    pango_layout_set_markup(ly, markup, -1);
    return ly;
}

double dr_text_width(cairo_t *cr, const char *font, const char *markup)
{
    PangoLayout *ly = layout(cr, font, markup);
    int w, h;
    pango_layout_get_pixel_size(ly, &w, &h);
    g_object_unref(ly);
    return w;
}

double dr_text(cairo_t *cr, const char *font, const char *markup, double x, double y, int align)
{
    PangoLayout *ly = layout(cr, font, markup);
    int w, h;
    pango_layout_get_pixel_size(ly, &w, &h);
    double base = pango_layout_get_baseline(ly) / (double)PANGO_SCALE;
    double x0 = align == 1 ? x - w / 2.0 : align == 2 ? x - w : x;
    cairo_move_to(cr, x0, y - base);
    pango_cairo_show_layout(cr, ly);
    g_object_unref(ly);
    return w;
}

double dr_nice(double range, int n)
{
    if (!(range > 0) || n < 1) return 1.0;
    double raw = range / n, p = pow(10, floor(log10(raw))), m = raw / p;
    return p * (m < 1.5 ? 1 : m < 3.5 ? 2 : m < 7.5 ? 5 : 10);
}

void dr_fmt(double v, double step, char *out, int len)
{
    int d = step > 0 ? (int)-floor(log10(step) + 1e-9) : 0;
    if (d < 0) d = 0;
    if (d > 6) d = 6;
    if (fabs(v) < step * 1e-6) v = 0;
    snprintf(out, (size_t)len, "%.*f", d, v);
}

void dr_span_years(double y, char *out, int len)
{
    y = fabs(y);
    if (y >= 1e6) snprintf(out, (size_t)len, "%.3g Ma", y / 1e6);
    else if (y >= 1e4) snprintf(out, (size_t)len, "%.3g ka", y / 1e3);
    else if (y >= 10) snprintf(out, (size_t)len, "%.0f a", y);
    else snprintf(out, (size_t)len, "%.2g a", y);
}

void dr_year_label(double y, double step, char *out, int len)
{
    if (fabs(y) >= 1e6 && step >= 1e5) snprintf(out, (size_t)len, "%.*f Ma", step >= 1e6 ? 0 : 1, y / 1e6);
    else if (fabs(y) >= 1e5 && step >= 1e3) snprintf(out, (size_t)len, "%.*f ka", step >= 1e4 ? 0 : 1, y / 1e3);
    else dr_fmt(y, step, out, len);
}
