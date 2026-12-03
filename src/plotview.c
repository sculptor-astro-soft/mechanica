/* Mechanica — Gráficas: los elementos contra el tiempo, apilados (alto : ancho = 1 : 4) y compartiendo el eje del
 * tiempo; los clones en línea fina, el objeto nominal grueso. Portado de Orbit Lab (Plot.kt, ResultScreen.kt).
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "plot.h"
#include "views.h"
#include "i18n.h"
#include "draw.h"
#include "../core/kepler.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ el dibujo de una gráfica */

void plot_draw(cairo_t *cr, double ox, double oy, double w, double h, const double *years, int n, const PlotSeries *s,
               int ns, const char *title, double x0, double x1, int xlabels)
{
    double left = PLOT_LEFT, right = PLOT_RIGHT, top = 6, bottom = xlabels ? 20 : 4;
    double pw = w - left - right, ph = h - top - bottom;
    if (pw <= 10 || ph <= 10) return;
    double xa = fmin(x0, x1), xb = fmax(x0, x1);
    /* el rango visible de y */
    double lo = INFINITY, hi = -INFINITY;
    for (int q = 0; q < ns; q++)
        for (int k = 0; k < n && k < s[q].n; k++) {
            if (years[k] < xa || years[k] > xb) continue;
            double v = s[q].y[k];
            if (!isfinite(v)) continue;
            if (v < lo) lo = v;
            if (v > hi) hi = v;
        }
    if (lo > hi) { lo = 0; hi = 1; }
    /* una serie casi constante (2 cuerpos, o el ruido de los floats): la línea al medio y números legibles */
    double minspan = fmax(1e-5 * fmax(fabs(lo), fabs(hi)), 1e-9);
    if (hi - lo < minspan) { double mid = (hi + lo) / 2; lo = mid - minspan / 2; hi = mid + minspan / 2; }
    double pad = (hi - lo) * 0.06;
    lo -= pad; hi += pad;
#define PX(x) (ox + left + ((x) - x0) / (x1 - x0) * pw)
#define PY(y) (oy + top + (hi - (y)) / (hi - lo) * ph)
    char buf[64];
    double dash[2] = { 3, 3 };
    cairo_set_line_width(cr, 1);
    /* la grilla y los números */
    double ys = dr_nice(hi - lo, ph < 90 ? 3 : 5);
    for (double y = ceil(lo / ys) * ys; y <= hi; y += ys) {
        dr_rgb(cr, DR_GRID, 1);
        cairo_set_dash(cr, dash, 2, 0);
        cairo_move_to(cr, ox + left, floor(PY(y)) + 0.5);
        cairo_line_to(cr, ox + left + pw, floor(PY(y)) + 0.5);
        cairo_stroke(cr);
        cairo_set_dash(cr, NULL, 0, 0);
        dr_fmt(y, ys, buf, sizeof buf);
        dr_rgb(cr, DR_INK, 0.85);
        dr_text(cr, "Sans 8", buf, ox + left - 4, PY(y) + 4, 2);
    }
    double xs = dr_nice(xb - xa, (int)fmax(3, pw / 80));
    for (double x = ceil(xa / xs) * xs; x <= xb; x += xs) {
        dr_rgb(cr, DR_GRID, 1);
        cairo_set_dash(cr, dash, 2, 0);
        cairo_move_to(cr, floor(PX(x)) + 0.5, oy + top);
        cairo_line_to(cr, floor(PX(x)) + 0.5, oy + top + ph);
        cairo_stroke(cr);
        cairo_set_dash(cr, NULL, 0, 0);
        if (xlabels) {
            dr_year_label(x, xs, buf, sizeof buf);
            dr_rgb(cr, DR_INK, 0.85);
            dr_text(cr, "Sans 8", buf, PX(x), oy + h - 5, 1);
        }
    }
    dr_rgb(cr, DR_INK, 0.9);
    cairo_rectangle(cr, ox + left + 0.5, oy + top + 0.5, pw, ph);
    cairo_stroke(cr);
    /* el nombre del elemento, vertical a la izquierda de los números del eje */
    cairo_save(cr);
    cairo_translate(cr, ox + 15, oy + top + ph / 2);
    cairo_rotate(cr, -MC_PI / 2);
    dr_text(cr, "Sans Bold 9.5", title, 0, 0, 1);
    cairo_restore(cr);
    /* las líneas, recortadas al marco */
    cairo_save(cr);
    cairo_rectangle(cr, ox + left, oy + top, pw, ph);
    cairo_clip(cr);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    for (int q = 0; q < ns; q++) {
        const PlotSeries *se = &s[q];
        cairo_set_source_rgba(cr, se->rgb[0], se->rgb[1], se->rgb[2], se->alpha);
        int m = se->n < n ? se->n : n;
        if (se->dots) {
            for (int k = 0; k < m; k++) {
                if (years[k] < xa || years[k] > xb || !isfinite(se->y[k])) continue;
                cairo_rectangle(cr, PX(years[k]) - se->width / 2, PY(se->y[k]) - se->width / 2, se->width, se->width);
            }
            cairo_fill(cr);
            continue;
        }
        cairo_set_line_width(cr, se->width);
        /* a lo sumo unos dos puntos por píxel, guardando los extremos de los que se saltean */
        int vis = 0;
        for (int k = 0; k < m; k++) if (years[k] >= xa && years[k] <= xb) vis++;
        int stride = vis > 2 * pw ? (int)(vis / (2 * pw)) : 1;
        int pen = 0;
        for (int k = 0; k < m; k += stride) {
            int kk = k + stride < m ? k + stride : m;
            /* uno antes y uno después del borde, para que la línea llegue */
            if ((years[k] < xa || years[k] > xb) && !(kk < m && years[kk] >= xa && years[kk] <= xb) &&
                !(k > 0 && years[k - 1] >= xa && years[k - 1] <= xb)) { pen = 0; continue; }
            float v = se->y[k];
            if (!isfinite(v)) { pen = 0; continue; }
            if (stride > 1) {
                float mn = v, mx = v;
                for (int j = k; j < kk; j++) { float u = se->y[j]; if (isfinite(u)) { if (u < mn) mn = u; if (u > mx) mx = u; } }
                double X = PX(years[k]);
                if (!pen) { cairo_move_to(cr, X, PY(mn)); pen = 1; } else cairo_line_to(cr, X, PY(mn));
                cairo_line_to(cr, X, PY(mx));
            } else {
                if (!pen) { cairo_move_to(cr, PX(years[k]), PY(v)); pen = 1; } else cairo_line_to(cr, PX(years[k]), PY(v));
            }
        }
        cairo_stroke(cr);
    }
    cairo_restore(cr);
#undef PX
#undef PY
}

/* ------------------------------------------------------------------ los elementos */

enum { EL_A, EL_E, EL_I, EL_PERI, EL_M, EL_NODE, EL_Q, EL_T, EL_TJ, EL_ENERGY, EL_H, EL_CJ, EL_TP, EL_N };
static const char *EL_TITLE[EL_N] = { "a (au)", "e", "i (°)", "ω (°)", "M (°)", "Ω (°)", "q (au)", "T", "T<sub>J</sub>",
                                      "E (km²/s²)", "h (10⁹ km²/s)", "C<sub>J</sub>", "T<sub>P</sub>" };

static int element_set(const Views *v, int *els)
{
    int n = 0;
    if (v->plot_comet) { int c[] = { EL_Q, EL_E, EL_I, EL_PERI, EL_NODE, EL_T }; for (int k = 0; k < 6; k++) els[n++] = c[k]; }
    else { int c[] = { EL_A, EL_E, EL_I, EL_PERI, EL_M, EL_NODE }; for (int k = 0; k < 6; k++) els[n++] = c[k]; }
    if (!v->run) return n;
    if (v->run->problem == 0) { els[n++] = EL_ENERGY; els[n++] = EL_H; }
    else if (v->run->problem == 1) { if (v->r3_ok) { els[n++] = EL_CJ; els[n++] = EL_TP; } }
    else els[n++] = EL_TJ;
    return n;
}

static void values(const Views *v, int el, const RdParticle *p, float *out)
{
    const RunData *r = v->run;
    int jup = rd_planet(r, MC_JUPITER);
    for (int k = 0; k < r->ns; k++) {
        double a = p->a[k], e = p->e[k], val = NAN;
        if (k >= p->n || isnan(a)) { out[k] = NAN; continue; }
        switch (el) {
        case EL_A: val = a; break;
        case EL_E: val = e; break;
        case EL_I: val = p->i[k] / MC_DEG; break;
        case EL_PERI: val = p->peri[k] / MC_DEG; break;
        case EL_M: val = e < 1 ? p->m[k] / MC_DEG : NAN; break;
        case EL_NODE: val = p->node[k] / MC_DEG; break;
        case EL_Q: val = p->qmin[k]; break;
        case EL_T: {
            /* el año del último perihelio (o, hacia atrás, del próximo) */
            double nn = sqrt(MC_GM_SUN / fabs(a * a * a));
            val = rd_year(r->jd[k] - p->m[k] / nn);
            break;
        }
        case EL_TJ: {
            double aj = jup >= 0 && !isnan(r->pl[jup].a[k]) ? r->pl[jup].a[k] : 5.2026;
            val = mc_tisserand(a, e, p->i[k], aj);
            break;
        }
        case EL_ENERGY: val = -MC_GM_SUN / (2 * a) * pow(MC_AU_KM / MC_DAY_S, 2); break;
        case EL_H: val = sqrt(MC_GM_SUN * a * (1 - e * e)) * MC_AU_KM * MC_AU_KM / MC_DAY_S / 1e9; break;
        case EL_CJ: case EL_TP: {
            double o8[8];
            val = r3_rotating(&v->r3, r, p, k, o8) ? o8[el == EL_CJ ? 6 : 7] : NAN;
            break;
        }
        }
        out[k] = (float)val;
    }
}

#define PANEL_ASPECT 4.5

static gboolean on_plot_expose(GtkWidget *w, GdkEventExpose *ev, Views *v)
{
    (void)ev;
    GtkAllocation al;
    gtk_widget_get_allocation(w, &al);
    cairo_t *cr = gdk_cairo_create(gtk_widget_get_window(w));
    dr_rgb(cr, DR_BG, 1);
    cairo_paint(cr);
    const RunData *r = v->run;
    if (!r || !r->np || isnan(r->jd[0])) {
        dr_rgb(cr, DR_INK, 0.8);
        dr_text(cr, "Sans 10.5", r ? _("Esta integración todavía no tiene muestras.") : _("Elegí una integración en «Integraciones»."),
                al.width / 2.0, 60, 1);
        cairo_destroy(cr);
        return TRUE;
    }
    int els[12], ne = element_set(v, els);
    double ph = fmax(90, al.width / PANEL_ASPECT);
    double *years = malloc(sizeof(double) * (size_t)r->ns);
    for (int k = 0; k < r->ns; k++) years[k] = rd_year(r->jd[k]);
    PlotSeries *s = malloc(sizeof(PlotSeries) * (size_t)r->np);
    float *buf = malloc(sizeof(float) * (size_t)r->ns * (size_t)r->np);
    for (int q = 0; q < ne; q++) {
        int ns = 0;
        /* los clones primero (finos, translúcidos) y los nominales encima */
        for (int pass = 0; pass < 2; pass++)
            for (int k = 0; k < r->np; k++) {
                const RdParticle *p = &r->p[k];
                if ((p->clone == 0) != pass) continue;
                if (v->plot_only >= 0 && p->object != v->plot_only) continue;
                PlotSeries *se = &s[ns];
                float *y = buf + (size_t)ns * (size_t)r->ns;
                values(v, els[q], p, y);
                se->y = y;
                se->n = r->ns;
                dr_object_rgb(p->object, se->rgb);
                se->alpha = pass ? 1 : 0.38;
                se->width = pass ? 2.0 : 0.9;
                se->dots = 0;
                ns++;
            }
        plot_draw(cr, 0, q * ph, al.width, ph + (q == ne - 1 ? 16 : 0), years, r->ns, s, ns, EL_TITLE[els[q]], v->x0, v->x1,
                  q == ne - 1);
    }
    free(buf); free(s); free(years);
    cairo_destroy(cr);
    return TRUE;
}

static void update_range_label(Views *v)
{
    char a[48], b[48], *m;
    double st = dr_nice(fabs(v->x1 - v->x0), 4) / 10;
    dr_year_label(v->x0, st, a, sizeof a);
    dr_year_label(v->x1, st, b, sizeof b);
    m = g_strdup_printf(_("Años %s – %s · arrastrá para moverte, rueda para el zoom, doble clic para verlo todo"), a, b);
    gtk_label_set_text(GTK_LABEL(v->plot_range_label), m);
    g_free(m);
}

static void plot_resize(Views *v)
{
    if (!v->plot_area) return;
    int els[12], ne = element_set(v, els);
    GtkAllocation al;
    gtk_widget_get_allocation(gtk_widget_get_parent(v->plot_area), &al);
    int w = al.width > 50 ? al.width : 600;
    gtk_widget_set_size_request(v->plot_area, -1, (int)(ne * fmax(90, w / PANEL_ASPECT) + 20));
}

static void clamp_range(Views *v)
{
    double span = v->x1 - v->x0;
    if (span > v->full1 - v->full0) { v->x0 = v->full0; v->x1 = v->full1; return; }
    if (v->x0 < v->full0) { v->x0 = v->full0; v->x1 = v->full0 + span; }
    if (v->x1 > v->full1) { v->x1 = v->full1; v->x0 = v->full1 - span; }
}

static gboolean on_plot_press(GtkWidget *w, GdkEventButton *e, Views *v)
{
    (void)w;
    if (e->type == GDK_2BUTTON_PRESS) { v->x0 = v->full0; v->x1 = v->full1; }
    else if (e->button == 1) { v->dragging = 1; v->drag_x = e->x; }
    update_range_label(v);
    gtk_widget_queue_draw(v->plot_area);
    return TRUE;
}

static gboolean on_plot_release(GtkWidget *w, GdkEventButton *e, Views *v) { (void)w; (void)e; v->dragging = 0; return TRUE; }

static gboolean on_plot_motion(GtkWidget *w, GdkEventMotion *e, Views *v)
{
    if (!v->dragging) return FALSE;
    GtkAllocation al;
    gtk_widget_get_allocation(w, &al);
    double pw = al.width - PLOT_LEFT - PLOT_RIGHT;
    double dx = -(e->x - v->drag_x) / pw * (v->x1 - v->x0);
    v->drag_x = e->x;
    v->x0 += dx; v->x1 += dx;
    clamp_range(v);
    update_range_label(v);
    gtk_widget_queue_draw(w);
    return TRUE;
}

static gboolean on_plot_scroll(GtkWidget *w, GdkEventScroll *e, Views *v)
{
    if (!(e->state & GDK_CONTROL_MASK) && e->direction != GDK_SCROLL_UP && e->direction != GDK_SCROLL_DOWN) return FALSE;
    if (!(e->state & GDK_CONTROL_MASK) && !(e->state & GDK_SHIFT_MASK)) {
        /* la rueda sola hace zoom en el tiempo alrededor del puntero; con Mayúsculas se desplaza la página */
    } else if (e->state & GDK_SHIFT_MASK) return FALSE;
    GtkAllocation al;
    gtk_widget_get_allocation(w, &al);
    double pw = al.width - PLOT_LEFT - PLOT_RIGHT, f = (e->x - PLOT_LEFT) / pw;
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    double at = v->x0 + f * (v->x1 - v->x0), span = v->x1 - v->x0;
    double minspan = (v->full1 - v->full0) / 5000;
    span = e->direction == GDK_SCROLL_UP ? fmax(minspan, span / 1.5) : span * 1.5;
    v->x0 = at - f * span; v->x1 = v->x0 + span;
    clamp_range(v);
    update_range_label(v);
    gtk_widget_queue_draw(w);
    return TRUE;
}

static void on_plot_kind(GtkComboBox *c, Views *v)
{
    v->plot_comet = gtk_combo_box_get_active(c) == 1;
    plot_resize(v);
    gtk_widget_queue_draw(v->plot_area);
}

static void on_plot_obj(GtkComboBox *c, Views *v)
{
    v->plot_only = gtk_combo_box_get_active(c) - 1;
    gtk_widget_queue_draw(v->plot_area);
}

static void on_plot_alloc(GtkWidget *w, GtkAllocation *al, Views *v)
{
    (void)w; (void)al;
    static int busy;
    if (busy) return;
    busy = 1;
    plot_resize(v);
    busy = 0;
}

GtkWidget *plotview_build(Views *v)
{
    GtkWidget *box = gtk_vbox_new(FALSE, 2);
    GtkWidget *bar = gtk_hbox_new(FALSE, 6);
    gtk_container_set_border_width(GTK_CONTAINER(bar), 3);
    v->plot_kind = gtk_combo_box_new_text();
    gtk_combo_box_append_text(GTK_COMBO_BOX(v->plot_kind), _("Elementos asteroidales"));
    gtk_combo_box_append_text(GTK_COMBO_BOX(v->plot_kind), _("Elementos cometarios"));
    gtk_combo_box_set_active(GTK_COMBO_BOX(v->plot_kind), 0);
    gtk_widget_set_can_focus(v->plot_kind, FALSE);
    g_signal_connect(v->plot_kind, "changed", G_CALLBACK(on_plot_kind), v);
    v->plot_obj = gtk_combo_box_new_text();
    gtk_widget_set_can_focus(v->plot_obj, FALSE);
    g_signal_connect(v->plot_obj, "changed", G_CALLBACK(on_plot_obj), v);
    v->plot_range_label = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(v->plot_range_label), 0, 0.5);
    gtk_label_set_ellipsize(GTK_LABEL(v->plot_range_label), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(bar), v->plot_kind, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), v->plot_obj, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), v->plot_range_label, TRUE, TRUE, 4);
    gtk_box_pack_start(GTK_BOX(box), bar, FALSE, FALSE, 0);
    v->plot_area = gtk_drawing_area_new();
    gtk_widget_add_events(v->plot_area, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK | GDK_SCROLL_MASK);
    g_signal_connect(v->plot_area, "expose-event", G_CALLBACK(on_plot_expose), v);
    g_signal_connect(v->plot_area, "button-press-event", G_CALLBACK(on_plot_press), v);
    g_signal_connect(v->plot_area, "button-release-event", G_CALLBACK(on_plot_release), v);
    g_signal_connect(v->plot_area, "motion-notify-event", G_CALLBACK(on_plot_motion), v);
    g_signal_connect(v->plot_area, "scroll-event", G_CALLBACK(on_plot_scroll), v);
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_add_with_viewport(GTK_SCROLLED_WINDOW(sc), v->plot_area);
    g_signal_connect(sc, "size-allocate", G_CALLBACK(on_plot_alloc), v);
    gtk_box_pack_start(GTK_BOX(box), sc, TRUE, TRUE, 0);
    v->plot_only = -1;
    return box;
}

void plotview_set_run(Views *v)
{
    const RunData *r = v->run;
    GtkListStore *m = GTK_LIST_STORE(gtk_combo_box_get_model(GTK_COMBO_BOX(v->plot_obj)));
    gtk_list_store_clear(m);
    gtk_combo_box_append_text(GTK_COMBO_BOX(v->plot_obj), _("Todos los objetos"));
    for (int k = 0; r && k < r->nobj; k++) gtk_combo_box_append_text(GTK_COMBO_BOX(v->plot_obj), r->names[k]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(v->plot_obj), 0);
    gtk_widget_set_visible(v->plot_obj, r && r->nobj > 1);
    v->plot_only = -1;
    int comet = r && r->nobj > 0;
    for (int k = 0; r && k < r->nobj; k++) comet &= r->comet[k];
    gtk_combo_box_set_active(GTK_COMBO_BOX(v->plot_kind), comet ? 1 : 0);
    v->plot_comet = comet;
    v->full0 = 0; v->full1 = 1;
    if (r && r->ns > 0 && !isnan(r->jd[0])) {
        double a = rd_year(r->jd[0]), b = rd_year(r->jd[r->ns - 1]);
        if (isnan(b)) b = a + 1;
        v->full0 = fmin(a, b); v->full1 = fmax(a, b);
        if (v->full1 - v->full0 < 1e-9) v->full1 = v->full0 + 1;
    }
    v->x0 = v->full0; v->x1 = v->full1;
    update_range_label(v);
    plot_resize(v);
    gtk_widget_queue_draw(v->plot_area);
}
