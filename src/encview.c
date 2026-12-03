/* Mechanica — Encuentros: la lista de los acercamientos a los planetas (dentro de 3 radios de Hill) y, para el
 * elegido, la trayectoria relativa al planeta (la cónica de dos cuerpos por el punto más cercano, a escala). Doble
 * clic: las órbitas en ese momento. Portado de Orbit Lab (ResultScreen.kt, OrbitView.kt: EncounterDialog,
 * Planetocentric).
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "plot.h"
#include "draw.h"
#include "i18n.h"
#include "../core/kepler.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum { EC_OBJ, EC_PLANET, EC_DATE, EC_DIST, EC_VREL, EC_DA, EC_DE, EC_DQ, EC_E, EC_TJ, EC_INDEX, EC_N };

static void fmt_dist(double au, McBodyId b, char *out, int len)
{
    double km = au * MC_AU_KM;
    if (km < 1e6) {
        double rb = MC_BODIES[b].radius_km;
        snprintf(out, (size_t)len, "%.0f km (%.1f R)", km, km / rb);
    } else snprintf(out, (size_t)len, "%.4f ua", au);
}

static double nice_len(double x)
{
    if (!(x > 0)) return 1;
    double p = pow(10, floor(log10(x))), m = x / p;
    return p * (m < 2 ? 1 : m < 5 ? 2 : 5);
}

static gboolean on_enc_expose(GtkWidget *w, GdkEventExpose *ev, Views *v)
{
    (void)ev;
    GtkAllocation al;
    gtk_widget_get_allocation(w, &al);
    double W = al.width, H = al.height;
    cairo_t *cr = gdk_cairo_create(gtk_widget_get_window(w));
    dr_rgb(cr, DR_BG, 1);
    cairo_paint(cr);
    const RunData *r = v->run;
    if (!r || v->enc_sel < 0 || v->enc_sel >= r->nenc) {
        dr_rgb(cr, DR_INK, 0.8);
        dr_text(cr, "Sans 10", r && r->nenc ? _("Elegí un encuentro de la lista.") : _("No hubo encuentros con los planetas."), W / 2, H / 2, 1);
        cairo_destroy(cr);
        return TRUE;
    }
    const RdEncounter *e = &r->enc[v->enc_sel];
    if (isnan(e->rel[0])) {
        dr_rgb(cr, DR_INK, 0.8);
        dr_text(cr, "Sans 10", _("Esta integración no guardó el estado relativo del encuentro."), W / 2, H / 2, 1);
        cairo_destroy(cr);
        return TRUE;
    }
    double gm = mc_gm(MC_BODIES[e->body].gm_km);
    McOsc o = mc_elements(gm, e->rel);
    double q = o.q, rb = MC_BODIES[e->body].radius_km / MC_AU_KM;
    double rlim = fmax(4 * q, 10 * rb), scale = fmin(W, H) / 2 / rlim * 0.95, cx = W * 0.45, cy = H / 2;
#define SX(x) (cx + (x) * scale)
#define SY(y) (cy - (y) * scale)
    /* la órbita de la Luna, para la Tierra */
    if (e->body == MC_EARTH || e->body == MC_EMB) {
        double rm = 384400.0 / MC_AU_KM;
        if (rm < rlim * 1.5) {
            double dash[2] = { 4, 4 };
            dr_rgb(cr, DR_GRID, 1);
            cairo_set_dash(cr, dash, 2, 0);
            cairo_set_line_width(cr, 1);
            cairo_arc(cr, cx, cy, rm * scale, 0, 2 * MC_PI);
            cairo_stroke(cr);
            cairo_set_dash(cr, NULL, 0, 0);
        }
    }
    dr_rgb(cr, DR_GOLD, 1);
    cairo_arc(cr, cx, cy, fmax(2, rb * scale), 0, 2 * MC_PI);
    cairo_fill(cr);
    /* la cónica, con el pericentro a la derecha del planeta */
    double p = q * (1 + o.e), numax = o.e > 1 ? acos(-1 / o.e) * 0.999 : MC_PI;
    dr_object(cr, e->object, 1);
    cairo_set_line_width(cr, 2.2);
    int first = 1;
    for (int j = 0; j <= 400; j++) {
        double nu = -numax + 2 * numax * j / 400, rr = p / (1 + o.e * cos(nu));
        if (rr > rlim * 1.5 || rr < 0) { first = 1; continue; }
        double x = rr * cos(nu), y = rr * sin(nu);
        if (first) { cairo_move_to(cr, SX(x), SY(y)); first = 0; } else cairo_line_to(cr, SX(x), SY(y));
    }
    cairo_stroke(cr);
    cairo_arc(cr, SX(q), SY(0), 4, 0, 2 * MC_PI);
    cairo_fill(cr);
    /* el sentido del movimiento */
    double nua = 0.35, ra = p / (1 + o.e * cos(nua)), ax = SX(ra * cos(nua)), ay = SY(ra * sin(nua));
    double dir = atan2(ay - SY(0), ax - SX(q));
    cairo_set_line_width(cr, 1.6);
    for (int s = -1; s <= 1; s += 2) { cairo_move_to(cr, ax, ay); cairo_line_to(cr, ax + 9 * cos(dir + s * 2.6), ay + 9 * sin(dir + s * 2.6)); }
    cairo_stroke(cr);
    char buf[128], date[32];
    fmt_dist(e->dmin, e->body, buf, sizeof buf);
    dr_rgb(cr, DR_INK, 1);
    dr_text(cr, "Sans 9.5", buf, SX(q) + 8, SY(0) + 16, 0);
    /* la escala en km */
    double km = nice_len(rlim * MC_AU_KM / 3), px = km / MC_AU_KM * scale;
    cairo_set_line_width(cr, 1.2);
    cairo_move_to(cr, 10, H - 12);
    cairo_line_to(cr, 10 + px, H - 12);
    cairo_stroke(cr);
    snprintf(buf, sizeof buf, "%.0f km", km);
    dr_text(cr, "Sans 9", buf, 16 + px, H - 8, 0);
    /* el planeta y la fecha, v∞ y la desviación */
    rd_date(e->jd, date, sizeof date);
    double r0 = sqrt(e->rel[0] * e->rel[0] + e->rel[1] * e->rel[1] + e->rel[2] * e->rel[2]);
    double v2 = e->rel[3] * e->rel[3] + e->rel[4] * e->rel[4] + e->rel[5] * e->rel[5];
    double vinf = sqrt(fmax(0, v2 - 2 * gm / r0)) * MC_AU_KM / MC_DAY_S;
    char *t = g_strdup_printf("<b>%s · %s</b>", _(MC_BODIES[e->body].name), date);
    dr_rgb(cr, DR_GOLD, 1);
    dr_text(cr, "Sans 10.5", t, 10, 20, 0);
    g_free(t);
    if (o.e > 1) t = g_strdup_printf(_("v∞ %.2f km/s · desviación %.1f° · e = %.3f"), vinf, 2 * asin(1 / o.e) / MC_DEG, o.e);
    else t = g_strdup_printf(_("ligado al planeta por un tiempo · e = %.3f"), o.e);
    dr_rgb(cr, DR_INK, 1);
    dr_text(cr, "Sans 9.5", t, 10, 38, 0);
    g_free(t);
    dr_rgb(cr, DR_DIM, 1);
    dr_text(cr, "Sans 8.5", _("Dos cuerpos relativa al planeta (sin el Sol), a escala · doble clic en la lista: las órbitas"), W - 10, H - 8, 2);
#undef SX
#undef SY
    cairo_destroy(cr);
    return TRUE;
}

static void on_sel(GtkTreeSelection *sel, Views *v)
{
    GtkTreeModel *m;
    GtkTreeIter it;
    v->enc_sel = -1;
    if (gtk_tree_selection_get_selected(sel, &m, &it)) gtk_tree_model_get(m, &it, EC_INDEX, &v->enc_sel, -1);
    gtk_widget_queue_draw(v->enc_area);
}

static void on_activate(GtkTreeView *tv, GtkTreePath *path, GtkTreeViewColumn *col, Views *v)
{
    (void)col;
    GtkTreeIter it;
    int k;
    GtkTreeModel *m = gtk_tree_view_get_model(tv);
    if (!gtk_tree_model_get_iter(m, &it, path)) return;
    gtk_tree_model_get(m, &it, EC_INDEX, &k, -1);
    const RdEncounter *e = &v->run->enc[k];
    views_orbits_at(v, e->jd, e->body, e->object);
    GtkWidget *nb = gtk_widget_get_parent(v->page[PAGE_ORBITS]);
    if (GTK_IS_NOTEBOOK(nb)) gtk_notebook_set_current_page(GTK_NOTEBOOK(nb), gtk_notebook_page_num(GTK_NOTEBOOK(nb), v->page[PAGE_ORBITS]));
}

static void column(GtkWidget *tv, const char *title, int col, int sort, float xalign)
{
    GtkCellRenderer *c = gtk_cell_renderer_text_new();
    g_object_set(c, "xalign", xalign, NULL);
    GtkTreeViewColumn *tc = gtk_tree_view_column_new_with_attributes(title, c, "text", col, NULL);
    gtk_tree_view_column_set_sort_column_id(tc, sort);
    gtk_tree_view_column_set_resizable(tc, TRUE);
    gtk_tree_view_append_column(GTK_TREE_VIEW(tv), tc);
}

GtkWidget *encview_build(Views *v)
{
    GtkWidget *paned = gtk_vpaned_new();
    v->enc_store = gtk_list_store_new(EC_N, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING,
                                      G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_INT);
    v->enc_view = gtk_tree_view_new_with_model(GTK_TREE_MODEL(v->enc_store));
    column(v->enc_view, _("Objeto"), EC_OBJ, EC_OBJ, 0);
    column(v->enc_view, _("Planeta"), EC_PLANET, EC_PLANET, 0);
    column(v->enc_view, _("Fecha"), EC_DATE, EC_INDEX, 0);
    column(v->enc_view, _("Distancia mínima"), EC_DIST, EC_INDEX, 1);
    column(v->enc_view, _("v rel. (km/s)"), EC_VREL, EC_VREL, 1);
    column(v->enc_view, "Δa (ua)", EC_DA, EC_DA, 1);
    column(v->enc_view, "Δe", EC_DE, EC_DE, 1);
    column(v->enc_view, "Δq (ua)", EC_DQ, EC_DQ, 1);
    column(v->enc_view, _("E (km²/s²) antes → después"), EC_E, EC_E, 1);
    column(v->enc_view, _("T_J antes → después"), EC_TJ, EC_TJ, 1);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(v->enc_view)), "changed", G_CALLBACK(on_sel), v);
    g_signal_connect(v->enc_view, "row-activated", G_CALLBACK(on_activate), v);
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(sc), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(sc), v->enc_view);
    GtkWidget *top = gtk_vbox_new(FALSE, 2);
    v->enc_info = gtk_label_new("");
    gtk_misc_set_alignment(GTK_MISC(v->enc_info), 0, 0.5);
    gtk_misc_set_padding(GTK_MISC(v->enc_info), 4, 2);
    gtk_box_pack_start(GTK_BOX(top), v->enc_info, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(top), sc, TRUE, TRUE, 0);
    v->enc_area = gtk_drawing_area_new();
    g_signal_connect(v->enc_area, "expose-event", G_CALLBACK(on_enc_expose), v);
    gtk_paned_pack1(GTK_PANED(paned), top, TRUE, FALSE);
    gtk_paned_pack2(GTK_PANED(paned), v->enc_area, TRUE, FALSE);
    gtk_paned_set_position(GTK_PANED(paned), 220);
    v->enc_sel = -1;
    return paned;
}

void encview_set_run(Views *v)
{
    const RunData *r = v->run;
    gtk_list_store_clear(v->enc_store);
    v->enc_sel = -1;
    int shown = 0;
    int jp = r ? rd_planet(r, MC_JUPITER) : -1;
    double aj = jp >= 0 && !isnan(r->pl[jp].a_mean) ? r->pl[jp].a_mean : 5.2026;
    double kms2 = pow(MC_AU_KM / MC_DAY_S, 2);
    for (int k = 0; r && k < r->nenc && shown < 20000; k++) {
        const RdEncounter *e = &r->enc[k];
        char date[32], dist[64], vr[32], da[32], de[32], dq[32], obj[160];
        rd_date(e->jd, date, sizeof date);
        fmt_dist(e->dmin, e->body, dist, sizeof dist);
        snprintf(vr, sizeof vr, "%.2f", e->vrel);
        snprintf(da, sizeof da, "%+.4f", e->a1 - e->a0);
        snprintf(de, sizeof de, "%+.4f", e->e1 - e->e0);
        snprintf(dq, sizeof dq, "%+.4f", e->q1 - e->q0);
        /* la energía orbital específica heliocéntrica y T_J, antes y después del encuentro */
        char en[64], tj[64];
        snprintf(en, sizeof en, "%.2f → %.2f", -MC_GM_SUN / (2 * e->a0) * kms2, -MC_GM_SUN / (2 * e->a1) * kms2);
        snprintf(tj, sizeof tj, "%.4f → %.4f", mc_tisserand(e->a0, e->e0, e->i0 * MC_DEG, aj), mc_tisserand(e->a1, e->e1, e->i1 * MC_DEG, aj));
        const char *name = e->object >= 0 && e->object < r->nobj ? r->names[e->object] : "?";
        if (e->clone) snprintf(obj, sizeof obj, "%s · %s %d", name, _("clon"), e->clone);
        else snprintf(obj, sizeof obj, "%s%s", name, e->collision ? _(" · choque") : "");
        GtkTreeIter it;
        gtk_list_store_append(v->enc_store, &it);
        gtk_list_store_set(v->enc_store, &it, EC_OBJ, obj, EC_PLANET, _(MC_BODIES[e->body].name), EC_DATE, date, EC_DIST, dist,
                           EC_VREL, vr, EC_DA, da, EC_DE, de, EC_DQ, dq, EC_E, en, EC_TJ, tj, EC_INDEX, k, -1);
        shown++;
    }
    GtkTreeIter first;
    if (shown && gtk_tree_model_get_iter_first(GTK_TREE_MODEL(v->enc_store), &first))
        gtk_tree_selection_select_iter(gtk_tree_view_get_selection(GTK_TREE_VIEW(v->enc_view)), &first);
    char *t;
    if (!r || !r->nenc) t = g_strdup(_("Ningún encuentro dentro de 3 radios de Hill."));
    else t = g_strdup_printf(ngettext("%d encuentro dentro de 3 radios de Hill (doble clic: las órbitas en ese momento).",
                                         "%d encuentros dentro de 3 radios de Hill (doble clic: las órbitas en ese momento).", (gulong)r->nenc),
                             r->nenc);
    gtk_label_set_text(GTK_LABEL(v->enc_info), t);
    g_free(t);
    gtk_widget_queue_draw(v->enc_area);
}
