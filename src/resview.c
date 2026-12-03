/* Mechanica — Resonancias (N cuerpos): el ángulo crítico σ = u λ − w λ′ − (u − w) ϖ de la órbita nominal con el
 * planeta y la fracción elegidos (las cercanas a P/P′ medio, y las que la corrida encontró con ✓), y por dónde se
 * mueve el objeto en los planos a–e, a–i, e–i y N–a sobre el fondo de los asteroides conocidos, con las curvas de
 * Tisserand, los grupos, las resonancias de movimientos medios y las familias. Portado de Orbit Lab
 * (ResonanceView.kt, Belt.kt).
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "plot.h"
#include "draw.h"
#include "i18n.h"
#include "../core/kepler.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void res_label(int u, int w, char *out, int len) { snprintf(out, (size_t)len, "%d:%d", u > w ? u : w, u > w ? w : u); }

static const RdParticle *nominal(const Views *v)
{
    int k = v->run ? rd_nominal(v->run, v->res_obj_k) : -1;
    return k >= 0 ? &v->run->p[k] : NULL;
}

/* Los planetas que se ofrecen: todos menos la Luna (índices en RunData.pl). */
static int planets(const RunData *r, int *out)
{
    int n = 0;
    for (int k = 0; k < r->npl; k++) if (r->pl[k].body != MC_MOON) out[n++] = k;
    return n;
}

static double mean_a(const RdParticle *p)
{
    double s = 0;
    int c = 0;
    for (int k = 0; k < p->n; k++) if (!isnan(p->a[k]) && p->a[k] > 0) { s += p->a[k]; c++; }
    return c ? s / c : NAN;
}

static int planet_pl(const Views *v)
{
    int ids[MC_NBODIES], n = planets(v->run, ids);
    return v->res_planet_k >= 0 && v->res_planet_k < n ? ids[v->res_planet_k] : -1;
}

/* ------------------------------------------------------------------ σ contra el tiempo */

static gboolean on_sigma_expose(GtkWidget *w, GdkEventExpose *ev, Views *v)
{
    (void)ev;
    GtkAllocation al;
    gtk_widget_get_allocation(w, &al);
    cairo_t *cr = gdk_cairo_create(gtk_widget_get_window(w));
    dr_rgb(cr, DR_BG, 1);
    cairo_paint(cr);
    const RunData *r = v->run;
    const RdParticle *p = nominal(v);
    int q = r ? planet_pl(v) : -1;
    if (!p || q < 0 || !p->n) {
        dr_rgb(cr, DR_INK, 0.8);
        dr_text(cr, "Sans 10", r && !r->npl ? _("Esta integración no guardó los planetas (planets.csv): sin ellos no hay ángulo crítico. "
                                                "Las integraciones nuevas los guardan siempre.")
                                             : _("Sin datos para el ángulo crítico."), al.width / 2.0, al.height / 2.0, 1);
        cairo_destroy(cr);
        return TRUE;
    }
    float *s = malloc(sizeof(float) * (size_t)r->ns);
    mc_critical_angle(p->n, p->node, p->peri, p->m, p->e, r->pl[q].lambda, v->res_u, v->res_w, s);
    for (int k = p->n; k < r->ns; k++) s[k] = NAN;
    double *years = malloc(sizeof(double) * (size_t)r->ns);
    for (int k = 0; k < r->ns; k++) years[k] = rd_year(r->jd[k]);
    PlotSeries se = { .y = s, .n = r->ns, .alpha = 1, .width = 2.2, .dots = 1 };
    dr_object_rgb(p->object, se.rgb);
    double y0 = years[0], y1 = years[r->ns - 1];
    if (isnan(y1)) y1 = y0 + 1;
    char t[96];
    snprintf(t, sizeof t, "σ (°)");
    plot_draw(cr, 0, 0, al.width, al.height, years, r->ns, &se, 1, t, fmin(y0, y1), fmax(y0, y1), 1);
    free(years);
    free(s);
    cairo_destroy(cr);
    return TRUE;
}

/* ------------------------------------------------------------------ los planos de elementos */

static double e_tisserand(double a, double tj, double aj)
{
    double x = (tj - aj / a) / 2;
    if (x < 0) return NAN;
    double ome2 = x * x * aj / a;
    return ome2 >= 0 && ome2 <= 1 ? sqrt(1 - ome2) : NAN;
}

typedef struct { const char *label; double a0, a1, emax; } Group;
static const Group GROUPS[] = { { "Hungaria", 1.78, 2.0, 0.18 }, { N_("Cinturón I"), 2.1, 2.5, 0.35 }, { "II", 2.5, 2.82, 0.35 },
                                { "III", 2.82, 3.27, 0.35 }, { "Cybele", 3.27, 3.7, 0.3 }, { "Hilda", 3.7, 4.2, 0.35 },
                                { N_("Troyanos"), 5.05, 5.4, 0.25 } };
typedef struct { const char *name; double a, e, i; } Family;
static const Family FAMILIES[] = { { "Hungaria", 1.94, 0.07, 21.5 }, { "Flora", 2.20, 0.145, 5.6 }, { "Vesta", 2.36, 0.099, 6.4 },
                                   { "Nysa–Polana", 2.42, 0.16, 2.7 }, { "Phocaea", 2.36, 0.20, 23.5 }, { "Eunomia", 2.64, 0.15, 13.0 },
                                   { "Gefion", 2.74, 0.13, 9.0 }, { "Koronis", 2.88, 0.05, 2.1 }, { "Eos", 3.01, 0.08, 10.0 },
                                   { "Themis", 3.14, 0.15, 1.1 }, { "Hygiea", 3.14, 0.13, 5.2 }, { "Veritas", 3.17, 0.06, 9.3 } };
static const int NEPTUNE_MMR[][2] = { { 1, 1 }, { 4, 3 }, { 3, 2 }, { 5, 3 }, { 7, 4 }, { 2, 1 }, { 5, 2 } };
static const int JUP_NA[][2] = { { 1, 3 }, { 2, 5 }, { 3, 7 }, { 1, 2 } };
static const int JUP_AE[][2] = { { 1, 4 }, { 1, 3 }, { 2, 5 }, { 3, 7 }, { 1, 2 }, { 2, 3 }, { 1, 1 } };

static cairo_surface_t *grid_image(BeltGrid *g)
{
    if (g->img) return g->img;
    int mx = 1;
    for (int k = 0; k < g->nx * g->ny; k++) if (g->d[k] > mx) mx = g->d[k];
    double lm = log(1.0 + mx);
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, g->nx, g->ny);
    unsigned char *px = cairo_image_surface_get_data(s);
    int stride = cairo_image_surface_get_stride(s);
    cairo_surface_flush(s);
    for (int iy = 0; iy < g->ny; iy++) {
        unsigned *row = (unsigned *)(px + (size_t)(g->ny - 1 - iy) * (size_t)stride);
        for (int ix = 0; ix < g->nx; ix++) {
            int v = g->d[iy * g->nx + ix];
            if (!v) { row[ix] = 0; continue; }
            int a = (int)(40 + 215 * log(1.0 + v) / lm);
            if (a > 255) a = 255;
            /* azul 6F92E0, premultiplicado */
            row[ix] = (unsigned)a << 24 | (unsigned)(0x6F * a / 255) << 16 | (unsigned)(0x92 * a / 255) << 8 | (unsigned)(0xE0 * a / 255);
        }
    }
    cairo_surface_mark_dirty(s);
    g->img = s;
    return s;
}

static double aj_of(const RunData *r, McBodyId b, double def)
{
    int k = rd_planet(r, b);
    return k >= 0 && !isnan(r->pl[k].a_mean) ? r->pl[k].a_mean : def;
}

/* Dónde vive el objeto: el Sistema Solar interior (hasta los Troyanos), el cinturón de Kuiper o el exterior. */
static int region_of(const RdParticle *p)
{
    double amax = 0, emax = 0, sum = 0;
    int n = 0;
    for (int k = 0; k < p->n; k++) {
        double a = p->a[k], e = p->e[k];
        if (isnan(a) || a <= 0 || e >= 1) { if (e >= 1) amax = INFINITY; continue; }
        amax = fmax(amax, a); emax = fmax(emax, e); sum += a; n++;
    }
    double am = n ? sum / n : 0;
    if (amax < 6) return 0;
    if (am >= 28 && am <= 62 && emax < 0.6) return 1;
    return 2;
}

typedef struct { double left, top, pw, ph, x0, x1, y0, y1; int logx; } Frame;
static double FX(const Frame *f, double x)
{
    if (f->logx) return f->left + (log(fmax(x, 1e-3)) - f->x0) / (f->x1 - f->x0) * f->pw;
    return f->left + (x - f->x0) / (f->x1 - f->x0) * f->pw;
}
static double FY(const Frame *f, double y) { return f->top + (f->y1 - y) / (f->y1 - f->y0) * f->ph; }

static void curve(cairo_t *cr, const Frame *f, double (*fn)(double, double), double par, const char *label, double at)
{
    dr_rgb(cr, DR_ORANGE, 1);
    cairo_set_line_width(cr, 1.6);
    int pen = 0;
    double a0 = f->logx ? exp(f->x0) : fmax(0.05, f->x0), a1 = f->logx ? exp(f->x1) : f->x1;
    for (int j = 0; j <= 500; j++) {
        double a = f->logx ? exp(f->x0 + (f->x1 - f->x0) * j / 500) : a0 + (a1 - a0) * j / 500;
        double e = fn(a, par);
        if (isnan(e) || e < 0 || e > 1) { pen = 0; continue; }
        if (!pen) { cairo_move_to(cr, FX(f, a), FY(f, e)); pen = 1; } else cairo_line_to(cr, FX(f, a), FY(f, e));
    }
    cairo_stroke(cr);
    double e = fn(at, par);
    if (!isnan(e) && e >= 0 && e <= 1 && at >= a0 && at <= a1) {
        cairo_set_source_rgb(cr, 0.88, 0.63, 0.44);
        dr_text(cr, "Sans 8", label, FX(f, at) + 3, FY(f, e) - 3, 0);
    }
}

static double c_tj3(double a, double aj) { return e_tisserand(a, 3, aj); }
static double c_tj2(double a, double aj) { return e_tisserand(a, 2, aj); }
static double c_qaj(double a, double aj) { return a < aj ? aj / a - 1 : NAN; }
static double c_qaj2(double a, double aj) { return a > aj ? 1 - aj / a : NAN; }
static double c_neo(double a, double x) { (void)x; return a > 1.3 ? 1 - 1.3 / a : NAN; }
static double c_qn(double a, double an) { return a > an ? 1 - an / a : NAN; }

static void axes(cairo_t *cr, const Frame *f, double W, double H, const char *xl, const char *yl, int fixed_log)
{
    char buf[32];
    dr_rgb(cr, DR_INK, 0.9);
    cairo_set_line_width(cr, 1);
    if (fixed_log) {
        static const double V[] = { 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000 };
        for (int k = 0; k < 10; k++) {
            if (log(V[k]) > f->x1) break;
            cairo_move_to(cr, FX(f, V[k]), f->top + f->ph);
            cairo_line_to(cr, FX(f, V[k]), f->top + f->ph + 3);
            cairo_stroke(cr);
            snprintf(buf, sizeof buf, "%.0f", V[k]);
            dr_text(cr, "Sans 8.5", buf, FX(f, V[k]), H - 5, 1);
        }
    } else {
        double xs = dr_nice(f->x1 - f->x0, 5);
        for (double x = ceil(f->x0 / xs) * xs; x <= f->x1 + 1e-9; x += xs) {
            cairo_move_to(cr, FX(f, x), f->top + f->ph);
            cairo_line_to(cr, FX(f, x), f->top + f->ph + 3);
            cairo_stroke(cr);
            dr_fmt(x, xs, buf, sizeof buf);
            dr_text(cr, "Sans 8.5", buf, FX(f, x), H - 5, 1);
        }
    }
    double ys = dr_nice(f->y1 - f->y0, 5);
    for (double y = ceil(f->y0 / ys) * ys; y <= f->y1 + 1e-9; y += ys) {
        cairo_move_to(cr, f->left - 3, FY(f, y));
        cairo_line_to(cr, f->left, FY(f, y));
        cairo_stroke(cr);
        dr_fmt(y, ys, buf, sizeof buf);
        dr_text(cr, "Sans 8.5", buf, f->left - 4, FY(f, y) + 4, 2);
    }
    cairo_rectangle(cr, f->left + 0.5, f->top + 0.5, f->pw, f->ph);
    cairo_stroke(cr);
    char *xa = g_strdup_printf("%s →", xl);
    dr_text(cr, "Sans 9", xa, f->left + f->pw - 6, f->top + f->ph - 5, 2);
    g_free(xa);
    dr_text(cr, "Sans 9", yl, f->left + 5, f->top + 16, 0);
    (void)W;
}

/* El camino del objeto: anillo al comienzo, disco al final, con su nombre. */
static void object_path(cairo_t *cr, const Frame *f, const RdParticle *p, const char *name, int plane)
{
    int k0 = -1, k1 = -1, pen = 0;
    dr_object(cr, p->object, 0.63);
    cairo_set_line_width(cr, 1.3);
    for (int k = 0; k < p->n; k++) {
        if (isnan(p->a[k]) || p->a[k] <= 0 || p->e[k] >= 1) { pen = 0; continue; }
        double x = plane == 2 ? p->e[k] : p->a[k], y = plane == 0 ? p->e[k] : p->i[k] / MC_DEG;
        if (!pen) { cairo_move_to(cr, FX(f, x), FY(f, y)); pen = 1; } else cairo_line_to(cr, FX(f, x), FY(f, y));
        if (k0 < 0) k0 = k;
        k1 = k;
    }
    cairo_stroke(cr);
    if (k0 < 0) return;
#define XO(k) FX(f, plane == 2 ? p->e[k] : p->a[k])
#define YO(k) FY(f, plane == 0 ? p->e[k] : p->i[k] / MC_DEG)
    dr_object(cr, p->object, 1);
    cairo_set_line_width(cr, 2);
    cairo_arc(cr, XO(k0), YO(k0), 5, 0, 2 * MC_PI);
    cairo_stroke(cr);
    cairo_arc(cr, XO(k1), YO(k1), 6, 0, 2 * MC_PI);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_stroke(cr);
    dr_object(cr, p->object, 1);
    char *m = g_markup_escape_text(name, -1), *b = g_strdup_printf("<b>%s</b>", m);
    double tw = dr_text_width(cr, "Sans 10", b);
    double nx = XO(k1) + 9;
    if (nx + tw > f->left + f->pw) dr_text(cr, "Sans 10", b, XO(k1) - 9, YO(k1) - 8, 2);
    else dr_text(cr, "Sans 10", b, nx, YO(k1) - 8, 0);
    g_free(b); g_free(m);
#undef XO
#undef YO
}

static void draw_outer(cairo_t *cr, double W, double H, const Views *v, const RdParticle *p, int plane)
{
    const RunData *r = v->run;
    Frame f = { 48, 10, W - 48 - 10, H - 10 - 22, 0, 1, 0, 1, 0 };
    if (plane == 3) {
        dr_rgb(cr, DR_INK, 0.9);
        cairo_rectangle(cr, f.left + 0.5, f.top + 0.5, f.pw, f.ph);
        cairo_stroke(cr);
        dr_text(cr, "Sans 10", _("N–a: solo para el cinturón de asteroides y el de Kuiper"), f.left + f.pw / 2, f.top + f.ph / 2, 1);
        return;
    }
    double amax = 0, imax = 0;
    for (int k = 0; k < p->n; k++)
        if (!isnan(p->a[k]) && p->a[k] > 0 && p->e[k] < 1) { amax = fmax(amax, p->a[k]); imax = fmax(imax, p->i[k] / MC_DEG); }
    double i1 = imax > 40 ? 180 : 45;
    if (plane == 2) { f.x0 = 0; f.x1 = 1; } else { f.logx = 1; f.x0 = 0; f.x1 = log(fmin(fmax(60, amax * 1.5), 2000)); }
    if (plane == 0) { f.y0 = 0; f.y1 = 1; } else { f.y0 = 0; f.y1 = i1; }
    cairo_save(cr);
    cairo_rectangle(cr, f.left, f.top, f.pw, f.ph);
    cairo_clip(cr);
    /* los objetos conocidos (la selección del MPC; rojos los cometas) */
    int nc;
    const CatEntry *cat = catalog_get(&nc, NULL);
    for (int pass = 0; pass < 2 && cat; pass++) {
        if (pass) cairo_set_source_rgba(cr, 1, 0.353, 0.353, 0.82);
        else cairo_set_source_rgba(cr, 0.435, 0.573, 0.878, 0.63);
        for (int k = 0; k < nc; k++) {
            const CatEntry *c = &cat[k];
            int comet = catalog_is_comet(c->cls);
            if (comet != pass || c->e >= 1) continue;
            double a = c->q / (1 - c->e), xx = plane == 2 ? c->e : a, yy = plane == 0 ? c->e : c->i;
            cairo_arc(cr, FX(&f, xx), FY(&f, yy), comet ? 2.2 : 1.1, 0, 2 * MC_PI);
            cairo_new_sub_path(cr);
        }
        cairo_fill(cr);
    }
    if (plane == 0) {
        double aj = aj_of(r, MC_JUPITER, 5.2026);
        curve(cr, &f, c_tj3, aj, "T<sub>J</sub> = 3", 2.5);
        curve(cr, &f, c_tj2, aj, "T<sub>J</sub> = 2", 12);
        curve(cr, &f, c_qaj, aj, "Q = a<sub>J</sub>", 3.2);
        curve(cr, &f, c_qaj2, aj, "q = a<sub>J</sub>", 15);
        curve(cr, &f, c_qn, 30.07, "q = a<sub>N</sub>", 100);
    }
    object_path(cr, &f, p, r->names[p->object], plane);
    cairo_restore(cr);
    axes(cr, &f, W, H, plane == 2 ? "e" : _("a (ua, log)"), plane == 0 ? "e" : "i (°)", plane != 2);
}

static void draw_phase(cairo_t *cr, double W, double H, const Views *v, const RdParticle *p, int plane)
{
    const RunData *r = v->run;
    double amin = INFINITY, amax = -INFINITY, sum = 0;
    int ng = 0;
    for (int k = 0; k < p->n; k++)
        if (!isnan(p->a[k]) && p->a[k] > 0 && p->e[k] < 1) { amin = fmin(amin, p->a[k]); amax = fmax(amax, p->a[k]); sum += p->a[k]; ng++; }
    if (!ng) return;
    double amean = sum / ng;
    int kb = amean >= 28 && amean <= 62;
    double aj = aj_of(r, MC_JUPITER, 5.2026);
    Frame f = { 48, 10, W - 48 - 10, H - 10 - 22, 0, 1, 0, 1, 0 };
    if (plane == 2) { f.x0 = 0; f.x1 = 1; f.y1 = 40; }
    else if (plane == 3) { if (kb) { f.x0 = 34; f.x1 = 52; } else { f.x0 = 2; f.x1 = 3.5; } f.y1 = 1; }
    else { if (kb) { f.x0 = 30; f.x1 = 60; } else { f.x0 = 1; f.x1 = 5.6; } f.y1 = plane == 0 ? 1 : 40; }
    if (plane != 2) {
        f.x0 = fmin(f.x0, amin - (amax - amin) * 0.05 - 0.02);
        f.x1 = fmax(f.x1, amax + (amax - amin) * 0.05 + 0.02);
    }
    if (plane == 1 || plane == 2)
        for (int k = 0; k < p->n; k++) if (!isnan(p->a[k]) && p->e[k] < 1) f.y1 = fmax(f.y1, p->i[k] / MC_DEG * 1.05);
    f.x0 = fmax(0, f.x0);
    const Belt *belt = belt_get();
    const BeltHist *hist = plane == 3 ? belt_hist(belt, kb ? "kb.na" : "osc.na") : NULL;
    if (hist) {
        int k0 = (int)((f.x0 - hist->x0) / (hist->x1 - hist->x0) * hist->n), k1 = (int)((f.x1 - hist->x0) / (hist->x1 - hist->x0) * hist->n) + 1;
        int pk = 1;
        for (int k = k0 < 0 ? 0 : k0; k < k1 && k < hist->n; k++) if (hist->d[k] > pk) pk = hist->d[k];
        f.y1 = pk * 1.12;
    }
    cairo_save(cr);
    cairo_rectangle(cr, f.left, f.top, f.pw, f.ph);
    cairo_clip(cr);
    /* los asteroides conocidos */
    if (plane != 3 && belt) {
        static const char *PL[3] = { "ae", "ai", "ei" };
        char key[16];
        snprintf(key, sizeof key, "%s.%s", kb ? "kb" : "osc", PL[plane]);
        BeltGrid *g = (BeltGrid *)belt_grid(belt, key);
        if (!g) { snprintf(key, sizeof key, "osc.%s", PL[plane]); g = (BeltGrid *)belt_grid(belt, key); }
        if (g) {
            cairo_surface_t *img = grid_image(g);
            double gx0 = FX(&f, g->x0), gx1 = FX(&f, g->x1), gy0 = FY(&f, g->y1), gy1 = FY(&f, g->y0);
            cairo_save(cr);
            cairo_translate(cr, gx0, gy0);
            cairo_scale(cr, (gx1 - gx0) / g->nx, (gy1 - gy0) / g->ny);
            cairo_set_source_surface(cr, img, 0, 0);
            cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
            cairo_paint(cr);
            cairo_restore(cr);
        }
    }
    if (hist) {
        cairo_set_source_rgb(cr, 0.91, 0.64, 0.23);
        double bw = (hist->x1 - hist->x0) / hist->n;
        int join = (int)ceil(1.5 * (f.x1 - f.x0) / f.pw / bw);
        if (join < 1) join = 1;
        for (int k = 0; k < hist->n; k += join) {
            int s = 0;
            for (int j = k; j < hist->n && j < k + join; j++) s += hist->d[j];
            double xa = hist->x0 + k * bw, xb = xa + join * bw;
            if (xb >= f.x0 && xa <= f.x1 && s > 0) cairo_rectangle(cr, FX(&f, xa), FY(&f, (double)s / join), FX(&f, xb) - FX(&f, xa), FY(&f, 0) - FY(&f, (double)s / join));
        }
        cairo_fill(cr);
    }
    double dash[2] = { 3, 3 };
    if (plane == 0 && !kb) {
        curve(cr, &f, c_tj3, aj, "T<sub>J</sub> = 3", 2.3);
        curve(cr, &f, c_tj2, aj, "T<sub>J</sub> = 2", fmin(f.x1 * 0.9, 7));
        curve(cr, &f, c_qaj, aj, "Q = a<sub>J</sub>", 3.4);
        curve(cr, &f, c_qaj2, aj, "q = a<sub>J</sub>", fmin(f.x1 * 0.95, 7.5));
        curve(cr, &f, c_neo, 0, _("q = 1,3 ua (NEO)"), 1.5);
        cairo_set_dash(cr, dash, 2, 0);
        cairo_set_line_width(cr, 1);
        for (size_t k = 0; k < sizeof GROUPS / sizeof GROUPS[0]; k++) {
            const Group *g = &GROUPS[k];
            if (g->a1 < f.x0 || g->a0 > f.x1) continue;
            dr_rgb(cr, DR_CYAN, 0.67);
            cairo_rectangle(cr, FX(&f, g->a0), FY(&f, g->emax), FX(&f, g->a1) - FX(&f, g->a0), FY(&f, 0) - FY(&f, g->emax));
            cairo_stroke(cr);
            dr_rgb(cr, DR_CYAN, 1);
            dr_text(cr, "Sans 8", _(g->label), FX(&f, g->a0) + 2, FY(&f, g->emax) - 3, 0);
        }
        cairo_set_dash(cr, NULL, 0, 0);
    }
    /* las resonancias seculares (elementos propios de AstDyS) */
    if (!kb && plane != 3 && belt && belt_grid(belt, "pro.ae")) {
        static const char *SK[3] = { "nu6", "nu5", "nu16" };
        static const double SC[3][3] = { { 0.353, 0.706, 1 }, { 1, 0.5, 0.69 }, { 0.5, 0.88, 0.5 } };
        for (int s = 0; s < 3; s++) {
            const BeltPoints *pt = belt_points(belt, SK[s]);
            if (!pt) continue;
            cairo_set_source_rgba(cr, SC[s][0], SC[s][1], SC[s][2], 0.75);
            for (int k = 0; k < pt->n; k++) {
                double xx = plane == 2 ? pt->p[3 * k + 1] : pt->p[3 * k], yy = plane == 0 ? pt->p[3 * k + 1] : pt->p[3 * k + 2];
                cairo_arc(cr, FX(&f, xx), FY(&f, yy), 1.3, 0, 2 * MC_PI);
                cairo_new_sub_path(cr);
            }
            cairo_fill(cr);
        }
    }
    /* las resonancias de movimientos medios (huecos de Kirkwood) */
    if (plane != 2) {
        double ap = kb ? aj_of(r, MC_NEPTUNE, 30.07) : aj;
        const int(*list)[2] = kb ? NEPTUNE_MMR : plane == 3 ? JUP_NA : JUP_AE;
        int n = kb ? 7 : plane == 3 ? 4 : 7;
        cairo_set_dash(cr, dash, 2, 0);
        cairo_set_line_width(cr, 1);
        for (int k = 0; k < n; k++) {
            double ar = ap * pow((double)list[k][0] / list[k][1], 2.0 / 3.0);
            if (ar < f.x0 || ar > f.x1) continue;
            dr_rgb(cr, DR_CYAN, 1);
            cairo_move_to(cr, FX(&f, ar), f.top + 14);
            cairo_line_to(cr, FX(&f, ar), f.top + f.ph);
            cairo_stroke(cr);
            char l[16];
            res_label(list[k][0], list[k][1], l, sizeof l);
            dr_text(cr, "Sans 8", l, FX(&f, ar), f.top + 11, 1);
        }
        cairo_set_dash(cr, NULL, 0, 0);
    }
    /* las familias (elementos propios) */
    if (!kb && plane != 3 && belt && belt_grid(belt, "pro.ae")) {
        dr_rgb(cr, DR_INK, 1);
        for (size_t k = 0; k < sizeof FAMILIES / sizeof FAMILIES[0]; k++) {
            const Family *fm = &FAMILIES[k];
            double xx = plane == 2 ? fm->e : fm->a, yy = plane == 0 ? fm->e : fm->i;
            if (xx < f.x0 || xx > f.x1 || yy > f.y1) continue;
            cairo_arc(cr, FX(&f, xx), FY(&f, yy), 2, 0, 2 * MC_PI);
            cairo_fill(cr);
            char b[48];
            snprintf(b, sizeof b, "<b>%s</b>", fm->name);
            dr_text(cr, "Sans 8.5", b, FX(&f, xx) + 3, FY(&f, yy) - 3, 0);
        }
    }
    /* el objeto */
    if (plane == 3) {
        int kl = -1;
        for (int k = 0; k < p->n; k++) if (!isnan(p->a[k]) && p->a[k] > 0 && p->e[k] < 1) kl = k;
        double xa = FX(&f, p->a[kl]);
        cairo_set_source_rgb(cr, 1, 0.3, 0.3);
        cairo_set_line_width(cr, 2);
        cairo_move_to(cr, xa, f.top);
        cairo_line_to(cr, xa, f.top + f.ph);
        cairo_stroke(cr);
        cairo_save(cr);
        cairo_translate(cr, xa, f.top);
        cairo_rotate(cr, -MC_PI / 2);
        char *m = g_markup_escape_text(r->names[p->object], -1), *b = g_strdup_printf("<b>%s</b>", m);
        dr_text(cr, "Sans 10", b, -6, -4, 2);
        g_free(b); g_free(m);
        cairo_restore(cr);
    } else object_path(cr, &f, p, r->names[p->object], plane);
    cairo_restore(cr);
    axes(cr, &f, W, H, plane == 2 ? "e" : _("a (ua)"), plane == 0 ? "e" : plane == 3 ? "N" : "i (°)", 0);
}

static gboolean on_phase_expose(GtkWidget *w, GdkEventExpose *ev, Views *v)
{
    (void)ev;
    GtkAllocation al;
    gtk_widget_get_allocation(w, &al);
    cairo_t *cr = gdk_cairo_create(gtk_widget_get_window(w));
    dr_rgb(cr, DR_BG, 1);
    cairo_paint(cr);
    const RdParticle *p = nominal(v);
    if (p && p->n) {
        if (region_of(p) == 2) draw_outer(cr, al.width, al.height, v, p, v->res_plane_k);
        else draw_phase(cr, al.width, al.height, v, p, v->res_plane_k);
    }
    cairo_destroy(cr);
    return TRUE;
}

/* ------------------------------------------------------------------ los controles */

static int busy;

static void update_text(Views *v)
{
    const RdParticle *p = nominal(v);
    int q = v->run ? planet_pl(v) : -1;
    if (!p || q < 0) { gtk_label_set_text(GTK_LABEL(v->res_info), ""); return; }
    GString *s = g_string_new(NULL);
    int d = v->res_u - v->res_w;
    if (d >= 0) g_string_append_printf(s, "σ = %d λ − %d λ′ − %d ϖ", v->res_u, v->res_w, d);
    else g_string_append_printf(s, "σ = %d λ − %d λ′ + %d ϖ", v->res_u, v->res_w, -d);
    g_string_append_printf(s, "   (P/P′ = %d/%d)", v->res_u, v->res_w);
    for (int k = 0; k < p->nres; k++) {
        const McResonance *e = &p->res[k];
        if (e->planet != q || e->u != v->res_u || e->w != v->res_w) continue;
        char a[48], b[48];
        double y0 = rd_year(fmin(e->t0, e->t1)), y1 = rd_year(fmax(e->t0, e->t1));
        dr_year_label(y0, 1, a, sizeof a);
        dr_year_label(y1, 1, b, sizeof b);
        g_string_append(s, "\n<span foreground='#2E7D32'>");
        g_string_append_printf(s, _("Libra entre %s y %s en torno a %.0f° (± %.0f°)."), a, b,
                               fabs(e->center) < 0.5 ? 0.0 : e->center, e->amp);
        g_string_append(s, "</span>");
    }
    gtk_label_set_markup(GTK_LABEL(v->res_info), s->str);
    g_string_free(s, TRUE);
}

/* Las fracciones: las encontradas por la corrida primero (✓), después las cercanas a P/P′ medio. */
static void fill_fractions(Views *v)
{
    busy = 1;
    GtkListStore *m = GTK_LIST_STORE(gtk_combo_box_get_model(GTK_COMBO_BOX(v->res_frac)));
    gtk_list_store_clear(m);
    v->nfrac = 0;
    const RdParticle *p = nominal(v);
    int q = v->run ? planet_pl(v) : -1;
    if (!p || q < 0) { busy = 0; return; }
    double ratio = pow(mean_a(p) / v->run->pl[q].a_mean, 1.5);
    for (int k = 0; k < p->nres && v->nfrac < 8; k++) {
        if (p->res[k].planet != q) continue;
        int dup = 0;
        for (int j = 0; j < v->nfrac; j++) dup |= v->fu[j] == p->res[k].u && v->fw[j] == p->res[k].w;
        if (!dup) { v->fu[v->nfrac] = p->res[k].u; v->fw[v->nfrac] = p->res[k].w; v->nfrac++; }
    }
    int found = v->nfrac, u[8], w[8], n = isfinite(ratio) ? mc_near_fractions(ratio, 5, u, w) : 0;
    for (int k = 0; k < n && v->nfrac < 6; k++) {
        int dup = 0;
        for (int j = 0; j < v->nfrac; j++) dup |= v->fu[j] == u[k] && v->fw[j] == w[k];
        if (!dup) { v->fu[v->nfrac] = u[k]; v->fw[v->nfrac] = w[k]; v->nfrac++; }
    }
    if (!v->nfrac) { v->fu[0] = v->fw[0] = 1; v->nfrac = 1; }
    for (int k = 0; k < v->nfrac; k++) {
        char l[24];
        res_label(v->fu[k], v->fw[k], l, sizeof l);
        if (k < found) strcat(l, " ✓");
        gtk_combo_box_append_text(GTK_COMBO_BOX(v->res_frac), l);
    }
    char *t = g_strdup_printf(_("P/P′ medio = %.4f; fracciones cercanas:"), ratio);
    gtk_widget_set_tooltip_text(v->res_frac, t);
    g_free(t);
    gtk_combo_box_set_active(GTK_COMBO_BOX(v->res_frac), 0);
    v->res_u = v->fu[0];
    v->res_w = v->fw[0];
    busy = 0;
}

static void redraw(Views *v)
{
    update_text(v);
    gtk_widget_queue_draw(v->res_sigma);
    gtk_widget_queue_draw(v->res_phase);
}

static void on_frac(GtkComboBox *c, Views *v)
{
    if (busy) return;
    int k = gtk_combo_box_get_active(c);
    if (k < 0 || k >= v->nfrac) return;
    v->res_u = v->fu[k];
    v->res_w = v->fw[k];
    redraw(v);
}

static void on_planet(GtkComboBox *c, Views *v)
{
    if (busy) return;
    v->res_planet_k = gtk_combo_box_get_active(c);
    fill_fractions(v);
    redraw(v);
}

/* El planeta más cercano en período a la órbita nominal. */
static void pick_planet(Views *v)
{
    const RdParticle *p = nominal(v);
    int ids[MC_NBODIES], n = v->run ? planets(v->run, ids) : 0, best = 0;
    if (p && n) {
        double am = mean_a(p), bd = INFINITY;
        for (int k = 0; k < n; k++) {
            double d = fabs(log(am / v->run->pl[ids[k]].a_mean));
            if (d < bd) { bd = d; best = k; }
        }
    }
    v->res_planet_k = best;
    busy = 1;
    gtk_combo_box_set_active(GTK_COMBO_BOX(v->res_planet), n ? best : -1);
    busy = 0;
    fill_fractions(v);
}

static void on_obj(GtkComboBox *c, Views *v)
{
    if (busy) return;
    v->res_obj_k = gtk_combo_box_get_active(c);
    pick_planet(v);
    redraw(v);
}

static void on_plane(GtkComboBox *c, Views *v)
{
    v->res_plane_k = gtk_combo_box_get_active(c);
    gtk_widget_queue_draw(v->res_phase);
}

static GtkWidget *combo(void)
{
    GtkWidget *c = gtk_combo_box_new_text();
    gtk_widget_set_can_focus(c, FALSE);
    return c;
}

static GtkWidget *caption(const char *markup)
{
    GtkWidget *l = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(l), markup);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    return l;
}

GtkWidget *resview_build(Views *v)
{
    GtkWidget *box = gtk_vbox_new(FALSE, 3);
    gtk_container_set_border_width(GTK_CONTAINER(box), 3);
    GtkWidget *bar = gtk_hbox_new(FALSE, 6);
    v->res_obj = combo();
    v->res_planet = combo();
    v->res_frac = combo();
    g_signal_connect(v->res_obj, "changed", G_CALLBACK(on_obj), v);
    g_signal_connect(v->res_planet, "changed", G_CALLBACK(on_planet), v);
    g_signal_connect(v->res_frac, "changed", G_CALLBACK(on_frac), v);
    char *t = g_strdup_printf("<b>%s</b>", _("Ángulo crítico"));
    gtk_box_pack_start(GTK_BOX(bar), caption(t), FALSE, FALSE, 0);
    g_free(t);
    gtk_box_pack_start(GTK_BOX(bar), v->res_obj, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), caption(_("con")), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), v->res_planet, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), caption(_("resonancia")), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), v->res_frac, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), bar, FALSE, FALSE, 0);
    v->res_info = caption("");
    gtk_label_set_line_wrap(GTK_LABEL(v->res_info), TRUE);
    gtk_box_pack_start(GTK_BOX(box), v->res_info, FALSE, FALSE, 0);
    GtkWidget *paned = gtk_vpaned_new();
    v->res_sigma = gtk_drawing_area_new();
    gtk_widget_set_size_request(v->res_sigma, -1, 150);
    g_signal_connect(v->res_sigma, "expose-event", G_CALLBACK(on_sigma_expose), v);
    GtkWidget *low = gtk_vbox_new(FALSE, 3);
    GtkWidget *bar2 = gtk_hbox_new(FALSE, 6);
    t = g_strdup_printf("<b>%s</b>", _("Por dónde se mueve"));
    gtk_box_pack_start(GTK_BOX(bar2), caption(t), FALSE, FALSE, 0);
    g_free(t);
    v->res_plane = combo();
    gtk_combo_box_append_text(GTK_COMBO_BOX(v->res_plane), "a – e");
    gtk_combo_box_append_text(GTK_COMBO_BOX(v->res_plane), "a – i");
    gtk_combo_box_append_text(GTK_COMBO_BOX(v->res_plane), "e – i");
    gtk_combo_box_append_text(GTK_COMBO_BOX(v->res_plane), "N – a");
    gtk_combo_box_set_active(GTK_COMBO_BOX(v->res_plane), 0);
    g_signal_connect(v->res_plane, "changed", G_CALLBACK(on_plane), v);
    gtk_box_pack_start(GTK_BOX(bar2), v->res_plane, FALSE, FALSE, 0);
    GtkWidget *hint = caption("");
    gtk_label_set_markup(GTK_LABEL(hint), _("<small>Fondo azul: los asteroides conocidos (elementos osculadores, MPC). Anillo: comienzo; disco: final. "
                                            "A trazos: resonancias con Júpiter (con Neptuno en el cinturón de Kuiper).</small>"));
    gtk_label_set_ellipsize(GTK_LABEL(hint), PANGO_ELLIPSIZE_END);
    gtk_widget_set_tooltip_text(hint, _("a–e: las curvas T_J = 3 y 2, Q = a_J, q = a_J y el límite NEO q = 1,3 ua, y los grupos (Hungaria, zonas del cinturón, Cybele, Hilda, Troyanos). "
                                        "De los elementos propios de AstDyS: las familias principales y los asteroides en las resonancias seculares ν6 (azul), ν5 (rosa) y ν16 (verde). "
                                        "Para objetos del Sistema Solar exterior el eje de a es logarítmico y los puntos son la selección del MPC (rojos: cometas)."));
    gtk_box_pack_start(GTK_BOX(bar2), hint, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(low), bar2, FALSE, FALSE, 0);
    v->res_phase = gtk_drawing_area_new();
    g_signal_connect(v->res_phase, "expose-event", G_CALLBACK(on_phase_expose), v);
    gtk_box_pack_start(GTK_BOX(low), v->res_phase, TRUE, TRUE, 0);
    gtk_paned_pack1(GTK_PANED(paned), v->res_sigma, TRUE, FALSE);
    gtk_paned_pack2(GTK_PANED(paned), low, TRUE, FALSE);
    gtk_paned_set_position(GTK_PANED(paned), 210);
    gtk_box_pack_start(GTK_BOX(box), paned, TRUE, TRUE, 0);
    GtkWidget *h2 = caption("");
    gtk_label_set_markup(GTK_LABEL(h2), _("<small>Si σ se queda en una parte del círculo (libración) el objeto está en la resonancia; si recorre todo 0–360° circula. "
                                          "✓: detectada por la integración. Solo la órbita nominal.</small>"));
    gtk_label_set_line_wrap(GTK_LABEL(h2), TRUE);
    gtk_box_pack_start(GTK_BOX(box), h2, FALSE, FALSE, 0);
    return box;
}

void resview_set_run(Views *v)
{
    const RunData *r = v->run;
    busy = 1;
    GtkListStore *m = GTK_LIST_STORE(gtk_combo_box_get_model(GTK_COMBO_BOX(v->res_obj)));
    gtk_list_store_clear(m);
    for (int k = 0; r && k < r->nobj; k++) gtk_combo_box_append_text(GTK_COMBO_BOX(v->res_obj), r->names[k]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(v->res_obj), 0);
    gtk_widget_set_visible(v->res_obj, r && r->nobj > 1);
    m = GTK_LIST_STORE(gtk_combo_box_get_model(GTK_COMBO_BOX(v->res_planet)));
    gtk_list_store_clear(m);
    int ids[MC_NBODIES], n = r ? planets(r, ids) : 0;
    for (int k = 0; k < n; k++) gtk_combo_box_append_text(GTK_COMBO_BOX(v->res_planet), _(MC_BODIES[r->pl[ids[k]].body].name));
    busy = 0;
    v->res_obj_k = 0;
    pick_planet(v);
    redraw(v);
}
