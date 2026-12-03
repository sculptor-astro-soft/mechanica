/* Mechanica — Rotante (3 cuerpos): el camino del objeto en el sistema que gira con el planeta, las regiones que
 * prohíbe su constante de Jacobi (curvas de velocidad cero), los puntos de Lagrange, y C_J y T_P a lo largo de la
 * corrida. Portado de Orbit Lab (R3.kt, RotatingView.kt).
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "plot.h"
#include "draw.h"
#include "i18n.h"
#include "../core/kepler.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ el problema restringido */

double r3_omega(const R3 *r3, double x, double y)
{
    double mu = r3->mu, r1 = sqrt((x + mu) * (x + mu) + y * y), r2 = sqrt((x - 1 + mu) * (x - 1 + mu) + y * y);
    return (x * x + y * y) / 2 + (1 - mu) / r1 + mu / r2;
}

static double fx(double mu, double x)
{
    double d1 = x + mu, d2 = x - 1 + mu;
    return x - (1 - mu) * d1 / pow(fabs(d1), 3) - mu * d2 / pow(fabs(d2), 3);
}

static double solve(double mu, double x)
{
    for (int k = 0; k < 60; k++) {
        double h = 1e-7, d = (fx(mu, x + h) - fx(mu, x - h)) / (2 * h), dx = fx(mu, x) / d;
        x -= dx;
        if (fabs(dx) < 1e-14) break;
    }
    return x;
}

int r3_init(R3 *r3, const RunData *r)
{
    memset(r3, 0, sizeof *r3);
    r3->planet = rd_planet(r, r->planet3);
    if (r3->planet < 0) r3->planet = r->npl ? 0 : -1;
    if (r3->planet < 0 || isnan(r->pl[r3->planet].a_mean)) return 0;
    const RdPlanet *pl = &r->pl[r3->planet];
    r3->gms = MC_GM_SUN;
    r3->gmp = mc_gm(MC_BODIES[pl->body].gm_km);
    r3->mu = r3->gmp / (r3->gms + r3->gmp);
    r3->ap = pl->a_mean;
    r3->n = sqrt((r3->gms + r3->gmp) / (r3->ap * r3->ap * r3->ap));
    double mu = r3->mu, rh = cbrt(mu / 3);
    r3->lx[0] = solve(mu, 1 - mu - rh);
    r3->lx[1] = solve(mu, 1 - mu + rh);
    r3->lx[2] = solve(mu, -1 - 5 * mu / 12);
    r3->lx[3] = r3->lx[4] = 0.5 - mu;
    r3->ly[3] = sqrt(3) / 2;
    r3->ly[4] = -sqrt(3) / 2;
    for (int k = 0; k < 5; k++) r3->cl[k] = 2 * r3_omega(r3, r3->lx[k], r3->ly[k]);
    return 1;
}

static double dot(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

int r3_rotating(const R3 *r3, const RunData *r, const RdParticle *t, int k, double out[8])
{
    if (r3->planet < 0 || k >= t->n || isnan(t->a[k])) return 0;
    const RdPlanet *pl = &r->pl[r3->planet];
    if (isnan(pl->a[k])) return 0;
    double s[6], p[6];
    mc_state_from_elements(r3->gms, t->a[k], t->e[k], t->i[k], t->node[k], t->peri[k], t->m[k], s);
    double node = pl->node[k], peri = pl->peri[k];
    mc_state_from_elements(r3->gms + r3->gmp, pl->a[k], fmax(0, pl->e[k]), pl->i[k], node, peri, pl->lambda[k] - node - peri, p);
    double rp = sqrt(dot(p, p));
    double xh[3] = { p[0] / rp, p[1] / rp, p[2] / rp };
    double hv[3] = { p[1] * p[5] - p[2] * p[4], p[2] * p[3] - p[0] * p[5], p[0] * p[4] - p[1] * p[3] };
    double h = sqrt(dot(hv, hv)), w = h / (rp * rp);
    double zh[3] = { hv[0] / h, hv[1] / h, hv[2] / h };
    double yh[3] = { zh[1] * xh[2] - zh[2] * xh[1], zh[2] * xh[0] - zh[0] * xh[2], zh[0] * xh[1] - zh[1] * xh[0] };
    double mu = r3->mu, rho[3], u[3];
    for (int q = 0; q < 3; q++) { rho[q] = s[q] - mu * p[q]; u[q] = s[3 + q] - mu * p[3 + q]; }
    double x = dot(rho, xh), y = dot(rho, yh), z = dot(rho, zh);
    double vx = dot(u, xh) + w * y, vy = dot(u, yh) - w * x, vz = dot(u, zh);
    double r1 = sqrt((x + mu * rp) * (x + mu * rp) + y * y + z * z);
    double r2 = sqrt((x - (1 - mu) * rp) * (x - (1 - mu) * rp) + y * y + z * z);
    double c = w * w * (x * x + y * y) + 2 * (r3->gms / r1 + r3->gmp / r2) - (vx * vx + vy * vy + vz * vz);
    double hs[3] = { s[1] * s[5] - s[2] * s[4], s[2] * s[3] - s[0] * s[5], s[0] * s[4] - s[1] * s[3] };
    double cosi = dot(hs, zh) / sqrt(dot(hs, hs)), a = t->a[k], e = t->e[k];
    out[0] = x; out[1] = y; out[2] = z; out[3] = vx; out[4] = vy; out[5] = vz;
    out[6] = c / ((r3->gms + r3->gmp) / rp);
    out[7] = r3->ap / a + 2 * cosi * sqrt(fabs(a / r3->ap * (1 - e * e)));
    return 1;
}

static const char *regime(const R3 *r3, double c)
{
    if (c > r3->cl[0]) return _("C > C<sub>L1</sub>: las curvas de velocidad cero están cerradas; el objeto no puede pasar entre la región interior a la órbita del planeta, la región alrededor del planeta y el exterior.");
    if (c > r3->cl[1]) return _("C<sub>L2</sub> &lt; C &lt; C<sub>L1</sub>: está abierto el cuello en L1 (entre la región interior y el planeta), el de L2 sigue cerrado.");
    if (c > r3->cl[2]) return _("C<sub>L3</sub> &lt; C &lt; C<sub>L2</sub>: abierto en L1 y L2: el objeto puede pasar de adentro hacia afuera pasando junto al planeta.");
    if (c > r3->cl[3]) return _("C<sub>L4</sub> &lt; C &lt; C<sub>L3</sub>: las regiones prohibidas son solo bandas alrededor de L4 y L5 (formas de renacuajo y herradura).");
    return _("C &lt; C<sub>L4</sub>: no hay región prohibida en el plano: el objeto puede llegar a cualquier punto.");
}

/* ------------------------------------------------------------------ las curvas de velocidad cero */

#define ZVC_N 300

static void zvc_compute(Views *v, double c, double half)
{
    if (v->zvc_forbidden && v->zvc_c == c && v->zvc_half == half) return;
    const R3 *r3 = &v->r3;
    int n = ZVC_N;
    free(v->zvc_forbidden); free(v->zvc_seg);
    v->zvc_forbidden = malloc((size_t)(n * n));
    double *f = malloc(sizeof(double) * (size_t)((n + 1) * (n + 1)));
#define NX(i) (-half + 2 * half * (i) / n)
#define NY(j) (half - 2 * half * (j) / n)
    for (int j = 0; j <= n; j++)
        for (int i = 0; i <= n; i++) f[j * (n + 1) + i] = 2 * r3_omega(r3, NX(i), NY(j)) - c;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) v->zvc_forbidden[j * n + i] = 2 * r3_omega(r3, NX(i + 0.5), NY(j + 0.5)) < c;
    int cap = 4096, ns = 0;
    float *seg = malloc(sizeof(float) * (size_t)cap);
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            double a = f[j * (n + 1) + i], b = f[j * (n + 1) + i + 1], d = f[(j + 1) * (n + 1) + i], e = f[(j + 1) * (n + 1) + i + 1];
            double px[4], py[4];
            int m = 0;
            double x0 = NX(i), x1 = NX(i + 1), y0 = NY(j), y1 = NY(j + 1);
#define EDGE(v1, v2, xa, ya, xb, yb) \
    if (((v1) < 0) != ((v2) < 0)) { double t = (v1) / ((v1) - (v2)); px[m] = (xa) + t * ((xb) - (xa)); py[m] = (ya) + t * ((yb) - (ya)); m++; }
            EDGE(a, b, x0, y0, x1, y0)
            EDGE(b, e, x1, y0, x1, y1)
            EDGE(d, e, x0, y1, x1, y1)
            EDGE(a, d, x0, y0, x0, y1)
#undef EDGE
            for (int q = 0; q + 1 < m; q += 2) {
                if (ns + 4 > cap) { cap *= 2; seg = realloc(seg, sizeof(float) * (size_t)cap); }
                seg[ns++] = (float)px[q]; seg[ns++] = (float)py[q]; seg[ns++] = (float)px[q + 1]; seg[ns++] = (float)py[q + 1];
            }
        }
#undef NX
#undef NY
    free(f);
    v->zvc_seg = seg;
    v->zvc_nseg = ns / 4;
    v->zvc_c = c;
    v->zvc_half = half;
    v->zvc_n = n;
}

/* ------------------------------------------------------------------ el camino del objeto */

static void rot_path(Views *v)
{
    free(v->rx_); free(v->ry_); free(v->rc_); free(v->rtp_);
    v->rx_ = v->ry_ = v->rc_ = v->rtp_ = NULL;
    v->rn = 0;
    const RunData *r = v->run;
    if (!r || !v->r3_ok) return;
    int pk = rd_nominal(r, v->rot_obj_k);
    if (pk < 0) return;
    int n = r->ns;
    v->rx_ = malloc(sizeof(float) * (size_t)n); v->ry_ = malloc(sizeof(float) * (size_t)n);
    v->rc_ = malloc(sizeof(float) * (size_t)n); v->rtp_ = malloc(sizeof(float) * (size_t)n);
    for (int k = 0; k < n; k++) {
        double o[8];
        if (r3_rotating(&v->r3, r, &r->p[pk], k, o)) {
            v->rx_[k] = (float)o[0]; v->ry_[k] = (float)o[1]; v->rc_[k] = (float)o[6]; v->rtp_[k] = (float)o[7];
        } else v->rx_[k] = v->ry_[k] = v->rc_[k] = v->rtp_[k] = NAN;
    }
    v->rn = n;
}

static double first_valid(const float *a, int n)
{
    for (int k = 0; k < n; k++) if (!isnan(a[k])) return a[k];
    return NAN;
}

static void update_info(Views *v)
{
    if (!v->rot_info) return;
    if (!v->rn || !v->r3_ok) { gtk_label_set_text(GTK_LABEL(v->rot_info), ""); return; }
    const R3 *r3 = &v->r3;
    double c0 = first_valid(v->rc_, v->rn), cmin = INFINITY, cmax = -INFINITY;
    for (int k = 0; k < v->rn; k++) if (!isnan(v->rc_[k])) { cmin = fmin(cmin, v->rc_[k]); cmax = fmax(cmax, v->rc_[k]); }
    int k = v->rot_k < v->rn ? v->rot_k : v->rn - 1;
    double ck = v->rc_[k], tpk = v->rtp_[k];
    const char *pname = _(MC_BODIES[v->run->pl[r3->planet].body].name);
    char *m = g_markup_printf_escaped("%s", pname);
    char *txt = g_strdup_printf(
        _("<b>C<sub>J</sub> = %.6f</b> al comienzo, %.6f ahora · variación %.1e · T<sub>P</sub> = %.4f\n"
          "C<sub>L1</sub> = %.5f   C<sub>L2</sub> = %.5f   C<sub>L3</sub> = %.5f   C<sub>L4,5</sub> = %.5f   "
          "(μ = %.3e; unidades: el radio de la órbita de %s, %.4f ua, su movimiento medio y la masa total)\n%s"),
        c0, ck, cmax - cmin, tpk, r3->cl[0], r3->cl[1], r3->cl[2], r3->cl[3], r3->mu, m, r3->ap, regime(r3, isnan(ck) ? c0 : ck));
    gtk_label_set_markup(GTK_LABEL(v->rot_info), txt);
    g_free(txt);
    g_free(m);
}

static double nice_len(double x)
{
    if (!(x > 0)) return 1;
    double p = pow(10, floor(log10(x))), m = x / p;
    return p * (m < 2 ? 1 : m < 5 ? 2 : 5);
}

static gboolean on_rot_expose(GtkWidget *w, GdkEventExpose *ev, Views *v)
{
    (void)ev;
    GtkAllocation al;
    gtk_widget_get_allocation(w, &al);
    double W = al.width, H = al.height;
    cairo_t *cr = gdk_cairo_create(gtk_widget_get_window(w));
    dr_rgb(cr, DR_BG, 1);
    cairo_paint(cr);
    const R3 *r3 = &v->r3;
    if (!v->run || !v->r3_ok || !v->rn) {
        dr_rgb(cr, DR_INK, 0.8);
        dr_text(cr, "Sans 10.5", _("Esta integración todavía no tiene muestras."), W / 2, 60, 1);
        cairo_destroy(cr);
        return TRUE;
    }
    int k = v->rot_k < v->rn ? v->rot_k : v->rn - 1;
    /* la extensión: el camino y la órbita del planeta */
    double ext = r3->ap * 1.15;
    for (int j = 0; j < v->rn; j++) if (!isnan(v->rx_[j])) ext = fmax(ext, fmax(fabs(v->rx_[j]), fabs(v->ry_[j])) * 1.08);
    ext = fmin(ext, r3->ap * 12);
    double e = ext / v->rot_zoom, s = fmin(W, H) / 2 / e;
#define X(x) (W / 2 + (x) * s)
#define Y(y) (H / 2 - (y) * s)
    /* las regiones prohibidas con la C de ahora (rayadas) y la curva de velocidad cero */
    double c = v->rc_[k];
    if (isnan(c)) c = first_valid(v->rc_, v->rn);
    double half = fmax(W, H) / 2 / s / r3->ap * 1.02;
    if (!isnan(c)) {
        zvc_compute(v, c, half);
        int n = v->zvc_n;
        double cell = 2 * half * r3->ap * s / n, hh = half * r3->ap;
        dr_rgb(cr, DR_INK, 0.13);
        for (int j = 0; j < n; j++) {
            int i0 = -1;
            for (int i = 0; i <= n; i++) {
                int fb = i < n && v->zvc_forbidden[j * n + i];
                if (fb && i0 < 0) i0 = i;
                if (!fb && i0 >= 0) { cairo_rectangle(cr, X(-hh) + i0 * cell, Y(hh) + j * cell, (i - i0) * cell + 0.5, cell + 0.5); i0 = -1; }
            }
        }
        cairo_fill(cr);
        /* el rayado, recortado a la región prohibida */
        cairo_save(cr);
        for (int j = 0; j < n; j++) {
            int i0 = -1;
            for (int i = 0; i <= n; i++) {
                int fb = i < n && v->zvc_forbidden[j * n + i];
                if (fb && i0 < 0) i0 = i;
                if (!fb && i0 >= 0) { cairo_rectangle(cr, X(-hh) + i0 * cell, Y(hh) + j * cell, (i - i0) * cell + 0.5, cell + 0.5); i0 = -1; }
            }
        }
        cairo_clip(cr);
        dr_rgb(cr, DR_INK, 0.35);
        cairo_set_line_width(cr, 1);
        for (double d = -H; d < W + H; d += 7) { cairo_move_to(cr, d, 0); cairo_line_to(cr, d + H, H); }
        cairo_stroke(cr);
        cairo_restore(cr);
        dr_rgb(cr, DR_INK, 0.95);
        cairo_set_line_width(cr, 1.6);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        for (int q = 0; q < v->zvc_nseg; q++) {
            const float *g = v->zvc_seg + 4 * q;
            cairo_move_to(cr, X(g[0] * r3->ap), Y(g[1] * r3->ap));
            cairo_line_to(cr, X(g[2] * r3->ap), Y(g[3] * r3->ap));
        }
        cairo_stroke(cr);
    }
    /* la órbita del planeta, un círculo alrededor del baricentro */
    dr_rgb(cr, DR_GRID, 1);
    cairo_set_line_width(cr, 1);
    cairo_arc(cr, X(0), Y(0), (1 - r3->mu) * r3->ap * s, 0, 2 * MC_PI);
    cairo_stroke(cr);
    /* el camino hasta la muestra k */
    dr_object(cr, v->rot_obj_k, 0.7);
    cairo_set_line_width(cr, 1.2);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    int pen = 0;
    for (int j = 0; j <= k; j++) {
        if (isnan(v->rx_[j])) { pen = 0; continue; }
        if (!pen) { cairo_move_to(cr, X(v->rx_[j]), Y(v->ry_[j])); pen = 1; } else cairo_line_to(cr, X(v->rx_[j]), Y(v->ry_[j]));
    }
    cairo_stroke(cr);
    /* el Sol, el planeta y los puntos de Lagrange */
    dr_rgb(cr, DR_GOLD, 1);
    cairo_arc(cr, X(-r3->mu * r3->ap), Y(0), 5, 0, 2 * MC_PI);
    cairo_fill(cr);
    dr_rgb(cr, DR_INK, 1);
    double px = X((1 - r3->mu) * r3->ap);
    cairo_arc(cr, px, Y(0), 4, 0, 2 * MC_PI);
    cairo_fill(cr);
    dr_text(cr, "Sans 9", _(MC_BODIES[v->run->pl[r3->planet].body].name), px + 6, Y(0) - 6, 0);
    dr_rgb(cr, DR_CYAN, 1);
    cairo_set_line_width(cr, 1.4);
    for (int q = 0; q < 5; q++) {
        double lx = X(r3->lx[q] * r3->ap), ly = Y(r3->ly[q] * r3->ap), d = 4;
        cairo_move_to(cr, lx - d, ly - d); cairo_line_to(cr, lx + d, ly + d);
        cairo_move_to(cr, lx - d, ly + d); cairo_line_to(cr, lx + d, ly - d);
        cairo_stroke(cr);
        char l[4];
        snprintf(l, sizeof l, "L%d", q + 1);
        dr_text(cr, "Sans 8.5", l, lx + 5, ly + 13, 0);
    }
    /* el objeto ahora */
    if (!isnan(v->rx_[k])) {
        dr_object(cr, v->rot_obj_k, 1);
        cairo_arc(cr, X(v->rx_[k]), Y(v->ry_[k]), 5, 0, 2 * MC_PI);
        cairo_fill(cr);
    }
    /* la escala y la fecha */
    double bar = nice_len(e / 2), bp = bar * s;
    char buf[64];
    dr_rgb(cr, DR_INK, 1);
    cairo_set_line_width(cr, 1.2);
    cairo_move_to(cr, 10, H - 12);
    cairo_line_to(cr, 10 + bp, H - 12);
    cairo_stroke(cr);
    snprintf(buf, sizeof buf, bar >= 1 ? "%.0f ua" : "%.2g ua", bar);
    dr_text(cr, "Sans 9", buf, 16 + bp, H - 8, 0);
    rd_date(v->run->jd[k], buf, sizeof buf);
    dr_text(cr, "Sans 10", buf, 10, 20, 0);
    dr_rgb(cr, DR_DIM, 1);
    dr_text(cr, "Sans 8.5", _("x hacia el planeta, origen en el baricentro · rayado: donde no puede estar · rueda: zoom"), W - 10, H - 8, 2);
#undef X
#undef Y
    cairo_destroy(cr);
    return TRUE;
}

static void rot_set_k(Views *v, int k)
{
    if (!v->rn) return;
    if (k < 0) k = 0;
    if (k >= v->rn) k = v->rn - 1;
    v->rot_k = k;
    gtk_range_set_value(GTK_RANGE(v->rot_scale), k);
    update_info(v);
    gtk_widget_queue_draw(v->rot_area);
}

static gboolean on_tick(gpointer data)
{
    Views *v = data;
    if (!v->rot_playing || !v->rn) { v->rot_timer = 0; return FALSE; }
    int k = v->rot_k + (v->rn / 500 > 1 ? v->rn / 500 : 1);
    if (k >= v->rn - 1) {
        rot_set_k(v, v->rn - 1);
        rotview_stop(v);
        return FALSE;
    }
    rot_set_k(v, k);
    return TRUE;
}

void rotview_stop(Views *v)
{
    v->rot_playing = 0;
    if (v->rot_timer) { g_source_remove(v->rot_timer); v->rot_timer = 0; }
    if (v->rot_play) gtk_button_set_label(GTK_BUTTON(v->rot_play), "▶");
}

static void on_alloc(GtkWidget *w, GtkAllocation *al, Views *v)
{
    (void)w;
    int want = al->width - 16, cur;
    gtk_widget_get_size_request(v->rot_info, &cur, NULL);
    if (want > 100 && abs(cur - want) > 8) gtk_widget_set_size_request(v->rot_info, want, -1);
}

static void on_play(GtkButton *b, Views *v)
{
    (void)b;
    if (v->rot_playing) { rotview_stop(v); return; }
    if (v->rot_k >= v->rn - 1) rot_set_k(v, 0);
    v->rot_playing = 1;
    gtk_button_set_label(GTK_BUTTON(v->rot_play), "❚❚");
    v->rot_timer = g_timeout_add(30, on_tick, v);
}

static void on_scale(GtkRange *rg, Views *v)
{
    int k = (int)gtk_range_get_value(rg);
    if (k != v->rot_k) { v->rot_k = k; update_info(v); gtk_widget_queue_draw(v->rot_area); }
}

static gboolean on_scale_press(GtkWidget *w, GdkEventButton *e, Views *v) { (void)w; (void)e; rotview_stop(v); return FALSE; }

static gboolean on_scroll(GtkWidget *w, GdkEventScroll *e, Views *v)
{
    if (e->direction == GDK_SCROLL_UP) v->rot_zoom = fmin(200, v->rot_zoom * 1.25);
    else if (e->direction == GDK_SCROLL_DOWN) v->rot_zoom = fmax(0.2, v->rot_zoom / 1.25);
    gtk_widget_queue_draw(w);
    return TRUE;
}

static gboolean on_press(GtkWidget *w, GdkEventButton *e, Views *v)
{
    if (e->type == GDK_2BUTTON_PRESS) { v->rot_zoom = 1; gtk_widget_queue_draw(w); }
    return TRUE;
}

static void on_all(GtkButton *b, Views *v) { (void)b; v->rot_zoom = 1; gtk_widget_queue_draw(v->rot_area); }

static void on_obj(GtkComboBox *c, Views *v)
{
    int k = gtk_combo_box_get_active(c);
    if (k < 0 || k == v->rot_obj_k) return;
    v->rot_obj_k = k;
    rot_path(v);
    update_info(v);
    gtk_widget_queue_draw(v->rot_area);
}

GtkWidget *rotview_build(Views *v)
{
    GtkWidget *box = gtk_vbox_new(FALSE, 2);
    v->rot_area = gtk_drawing_area_new();
    gtk_widget_add_events(v->rot_area, GDK_BUTTON_PRESS_MASK | GDK_SCROLL_MASK);
    g_signal_connect(v->rot_area, "expose-event", G_CALLBACK(on_rot_expose), v);
    g_signal_connect(v->rot_area, "scroll-event", G_CALLBACK(on_scroll), v);
    g_signal_connect(v->rot_area, "button-press-event", G_CALLBACK(on_press), v);
    g_signal_connect(v->rot_area, "size-allocate", G_CALLBACK(on_alloc), v);
    gtk_box_pack_start(GTK_BOX(box), v->rot_area, TRUE, TRUE, 0);
    GtkWidget *bar = gtk_hbox_new(FALSE, 4);
    gtk_container_set_border_width(GTK_CONTAINER(bar), 3);
    v->rot_play = gtk_button_new_with_label("▶");
    gtk_widget_set_can_focus(v->rot_play, FALSE);
    g_signal_connect(v->rot_play, "clicked", G_CALLBACK(on_play), v);
    v->rot_scale = gtk_hscale_new_with_range(0, 1, 1);
    gtk_scale_set_draw_value(GTK_SCALE(v->rot_scale), FALSE);
    gtk_widget_set_can_focus(v->rot_scale, FALSE);
    g_signal_connect(v->rot_scale, "value-changed", G_CALLBACK(on_scale), v);
    g_signal_connect(v->rot_scale, "button-press-event", G_CALLBACK(on_scale_press), v);
    v->rot_obj = gtk_combo_box_new_text();
    gtk_widget_set_can_focus(v->rot_obj, FALSE);
    g_signal_connect(v->rot_obj, "changed", G_CALLBACK(on_obj), v);
    GtkWidget *all = gtk_button_new_with_label(_("Todo"));
    gtk_widget_set_can_focus(all, FALSE);
    g_signal_connect(all, "clicked", G_CALLBACK(on_all), v);
    gtk_box_pack_start(GTK_BOX(bar), v->rot_play, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), v->rot_scale, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bar), v->rot_obj, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), all, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), bar, FALSE, FALSE, 0);
    v->rot_info = gtk_label_new("");
    gtk_label_set_line_wrap(GTK_LABEL(v->rot_info), TRUE);
    gtk_misc_set_alignment(GTK_MISC(v->rot_info), 0, 0);
    gtk_misc_set_padding(GTK_MISC(v->rot_info), 6, 4);
    gtk_box_pack_start(GTK_BOX(box), v->rot_info, FALSE, FALSE, 0);
    v->rot_zoom = 1;
    return box;
}

void rotview_set_run(Views *v)
{
    rotview_stop(v);
    const RunData *r = v->run;
    v->r3_ok = r && r->problem == MC_PROBLEM_THREE && r3_init(&v->r3, r);
    free(v->zvc_forbidden); v->zvc_forbidden = NULL;
    free(v->zvc_seg); v->zvc_seg = NULL;
    v->rot_obj_k = 0;
    GtkListStore *m = GTK_LIST_STORE(gtk_combo_box_get_model(GTK_COMBO_BOX(v->rot_obj)));
    gtk_list_store_clear(m);
    for (int k = 0; r && k < r->nobj; k++) gtk_combo_box_append_text(GTK_COMBO_BOX(v->rot_obj), r->names[k]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(v->rot_obj), 0);
    gtk_widget_set_visible(v->rot_obj, r && r->nobj > 1);
    rot_path(v);
    gtk_range_set_range(GTK_RANGE(v->rot_scale), 0, v->rn > 1 ? v->rn - 1 : 1);
    v->rot_k = v->rn ? v->rn - 1 : 0;
    gtk_range_set_value(GTK_RANGE(v->rot_scale), v->rot_k);
    v->rot_zoom = 1;
    update_info(v);
    gtk_widget_queue_draw(v->rot_area);
}
