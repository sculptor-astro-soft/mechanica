/* Mechanica — ventana principal.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior.
 *
 * Izquierda: «Corridas» (una ficha por integración) y «Objetos» (ejemplos, catálogo del MPC, órbitas propias).
 * Centro: los resultados en seis pestañas: Resumen, Gráficas, Órbitas, Rotante (3 cuerpos), Resonancias (N cuerpos) y
 * Encuentros (3 y N cuerpos); se muestran las que corresponden al problema de la corrida elegida.
 * Derecha: la corrida nueva (objeto, clones, perturbadores, intervalo, integrador, hilos).
 * Abajo: el avance de la corrida en curso y la barra de estado.
 */
#include "app.h"
#include "cli.h"
#include "version.h"
#include "splash.h"
#include "splash_img.h"
#include "app_icon.h"
#include "i18n.h"
#include "sculptor_icons.h"
#include "mc_icons.h"
#include "draw.h"
#include "../core/consts.h"
#include "../core/presets.h"

#include <gdk/gdkkeysyms.h>
#include <glib/gstdio.h>
#include <sys/stat.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/sas_compat.h"

const int MC_PLANET_IDS[MC_NPLANETS] = { MC_MERCURY, MC_VENUS, MC_EARTH, MC_MARS, MC_JUPITER, MC_SATURN, MC_URANUS,
                                         MC_NEPTUNE };
enum { OBJ_TEXT, OBJ_PRESET, OBJ_N };       /* OBJ_PRESET: el ejemplo (≥ 0), una entrada del catálogo (CAT_BASE + k), un grupo (< 0) */
enum { RUN_TEXT, RUN_DIR, RUN_N };
#define CAT_BASE 100000
#define CAT_GROUP(k) (-10 - (k))     /* el grupo de la clase k del catálogo (todavía sin llenar si su hijo es el «…») */
#define CAT_PLACEHOLDER (-2)

static const char *VIEW_NAMES[VIEW_N] = { N_("Resumen"), N_("Gráficas"), N_("Órbitas"), N_("Rotante"), N_("Resonancias"),
                                          N_("Encuentros") };
static const char *VIEW_ACTION[VIEW_N] = { "ViewSummary", "ViewPlots", "ViewOrbits", "ViewRotating", "ViewResonances",
                                           "ViewEncounters" };

/* ---------- utilidades ---------- */

void app_status(App *a, const char *fmt, ...)
{
    char s[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s, sizeof s, fmt, ap);
    va_end(ap);
    gtk_statusbar_pop(GTK_STATUSBAR(a->statusbar), 1);
    gtk_statusbar_push(GTK_STATUSBAR(a->statusbar), 1, s);
}

void app_redraw(App *a)
{
    if (a->summary_area) gtk_widget_queue_draw(a->summary_area);
}

/* ---------- tema ---------- */

void app_apply_theme(App *a)
{
    char **files = g_new0(char *, a->n_rc_default + 3);
    int k = 0;
    for (int i = 0; i < a->n_rc_default; i++) files[k++] = g_strdup(a->rc_default[i]);
    if (a->st.classic_theme) files[k++] = g_build_filename(app_datadir(), "themes", "classic.gtkrc", NULL);
    gtk_rc_set_default_files(files);
    gtk_rc_reparse_all_for_settings(gtk_settings_get_default(), TRUE);
    gtk_rc_reset_styles(gtk_settings_get_default());
    g_strfreev(files);
    if (a->toolbar) sculptor_toolbar_apply(a->toolbar, 0);
    app_redraw(a);
}

/* ---------- dibujo de las vistas ---------- */

typedef struct { double bg[3], ink[3], dim[3], gold[3]; } Palette;

/* Mechanica no es observacional: sin visión nocturna, una sola paleta (la de draw.h). */
static Palette palette(App *a)
{
    (void)a;
    Palette p;
    memcpy(p.bg, DR_BG, sizeof p.bg);
    memcpy(p.ink, DR_INK, sizeof p.ink);
    memcpy(p.dim, DR_DIM, sizeof p.dim);
    memcpy(p.gold, DR_GOLD, sizeof p.gold);
    return p;
}

static void rgb(cairo_t *cr, const double c[3], double alpha) { cairo_set_source_rgba(cr, c[0], c[1], c[2], alpha); }

static double text(cairo_t *cr, const char *font, const char *markup, double x, double y, double w, int center)
{
    PangoLayout *ly = pango_cairo_create_layout(cr);
    PangoFontDescription *fd = pango_font_description_from_string(font);
    pango_layout_set_font_description(ly, fd);
    if (w > 0) {
        pango_layout_set_width(ly, (int)(w * PANGO_SCALE));
        pango_layout_set_wrap(ly, PANGO_WRAP_WORD);
    }
    if (center) pango_layout_set_alignment(ly, PANGO_ALIGN_CENTER);
    pango_layout_set_markup(ly, markup, -1);
    cairo_move_to(cr, x, y);
    pango_cairo_show_layout(cr, ly);
    int lw, lh;
    pango_layout_get_pixel_size(ly, &lw, &lh);
    pango_font_description_free(fd);
    g_object_unref(ly);
    return lh;
}

static long dir_bytes(const char *dir)
{
    long total = 0;
    GDir *d = g_dir_open(dir, 0, NULL);
    if (!d) return 0;
    const char *n;
    while ((n = g_dir_read_name(d))) {
        char *f = g_build_filename(dir, n, NULL);
        GStatBuf st;
        if (g_stat(f, &st) == 0 && S_ISREG(st.st_mode)) total += (long)st.st_size;
        g_free(f);
    }
    g_dir_close(d);
    return total;
}

static const char *body_name(const char *key)
{
    for (int b = 0; b < MC_NBODIES; b++) if (!strcmp(MC_BODIES[b].key, key)) return _(MC_BODIES[b].name);
    return key;
}

/* El resumen de la corrida elegida en «Corridas»: run.json y summary.json de su carpeta. */
static void draw_run_summary(App *a, cairo_t *cr, double W, const Palette *p)
{
    const JVal *r = a->sel_run, *s = a->sel_summary;
    double x = 28, w = fmin(W - 56, 720), y = 20;
    const JVal *obs = json_get(r, "objects");
    GString *g = g_string_new("");
    const char *title = json_str(json_get(r, "title"), "");
    if (title[0]) {
        char *e = g_markup_escape_text(title, -1);
        g_string_append_printf(g, "%s\n<span size='small'>", e);
        g_free(e);
    }
    for (int k = 0; k < json_len(obs); k++) {
        char *e = g_markup_escape_text(json_str(json_get(json_at(obs, k), "name"), "?"), -1);
        g_string_append_printf(g, "%s%s", k ? ", " : "", e);
        g_free(e);
    }
    if (title[0]) g_string_append(g, "</span>");
    rgb(cr, p->gold, 1);
    y += text(cr, "Serif 17", g->str, x, y, w, 0) + 8;
    g_string_truncate(g, 0);
    const char *pr = json_str(json_get(r, "problem"), "n");
    if (!strcmp(pr, "two")) g_string_append(g, _("2 cuerpos: el Sol y los objetos"));
    else if (!strcmp(pr, "three"))
        g_string_append_printf(g, _("3 cuerpos: el Sol y %s (%s)"), body_name(json_str(json_get(r, "planet"), "jupiter")),
                               json_bool(json_get(r, "circular"), 1) ? _("órbita circular") : _("órbita real"));
    else {
        g_string_append(g, _("N cuerpos: el Sol"));
        const JVal *pl = json_get(r, "planets");
        for (int k = 0; k < json_len(pl); k++) g_string_append_printf(g, ", %s", body_name(json_str(json_at(pl, k), "")));
        if (json_bool(json_get(r, "moon"), 0)) g_string_append(g, _(" (la Tierra y la Luna aparte)"));
    }
    double years = json_num(json_get(r, "years"), 0);
    if (!strcmp(pr, "two")) {
        double d = s ? json_num(json_get(s, "jd_end"), 0) - json_num(json_get(s, "jd_start"), 0) : NAN;
        if (isfinite(d)) g_string_append_printf(g, _("\nUn período orbital: %.6g años (%.6g días)"), d / MC_YEAR_D, d);
        else g_string_append(g, _("\nUn período orbital"));
    } else g_string_append_printf(g, _("\n%.6g años hacia %s"), fabs(years), years < 0 ? _("atrás") : _("adelante"));
    int clones = 0;
    for (int k = 0; k < json_len(obs); k++) clones += (int)json_num(json_get(json_at(obs, k), "clones"), 0);
    if (clones) g_string_append_printf(g, _(", %d clones"), clones);
    g_string_append(g, _(" · IAS15"));
    if (s) {
        double j0 = json_num(json_get(s, "jd_start"), 0), j1 = json_num(json_get(s, "jd_reached"), 0);
        g_string_append_printf(g, _("\nDel año %.2f al %.2f%s · %.1f s de cálculo"),
                               2000 + (j0 - MC_J2000) / MC_YEAR_D, 2000 + (j1 - MC_J2000) / MC_YEAR_D,
                               json_bool(json_get(s, "cancelled"), 0) ? _(" (detenida)") : "", json_num(json_get(s, "wall_s"), 0));
        double ee = json_num(json_get(s, "energy_rel_error"), NAN);
        if (strcmp(pr, "two"))
            g_string_append_printf(g, _(" · planetas de %s"), json_str(json_get(s, "planets_from"), "?"));
        if (isfinite(ee) && strcmp(pr, "two")) g_string_append_printf(g, _(" · error de energía %.1e"), ee);
        const JVal *sm = json_get(s, "samples");
        g_string_append_printf(g, _("\n%.0f muestras cada %.4g días, en %s · %.1f MB en disco"),
                               json_num(json_get(sm, "count"), 0), json_num(json_get(sm, "interval_days"), 0),
                               json_str(json_get(sm, "format"), "csv"), dir_bytes(a->sel_dir) / 1e6);
    } else g_string_append(g, _("\nTodavía sin resultados (en curso o interrumpida)."));
    rgb(cr, p->ink, 1);
    y += text(cr, "Sans 10", g->str, x, y, w, 0) + 14;

    /* el destino de las partículas, objeto por objeto, y los encuentros */
    const JVal *ps = json_get(s, "particles");
    for (int oi = 0; s && oi < json_len(obs); oi++) {
        int n = 0, act = 0, col = 0, sun = 0, ej = 0;
        GHashTable *enc = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
        for (int k = 0; k < json_len(ps); k++) {
            const JVal *q = json_at(ps, k);
            if ((int)json_num(json_get(q, "object"), -1) != oi) continue;
            n++;
            const char *f = json_str(json_get(q, "fate"), "active");
            act += !strcmp(f, "active"); col += !strcmp(f, "planet"); sun += !strcmp(f, "sun"); ej += !strcmp(f, "ejected");
            const JVal *e = json_get(q, "encounters");
            for (int b = 0; e && b < e->n; b++) {
                double *v = g_hash_table_lookup(enc, e->keys[b]);
                if (!v) { v = g_new0(double, 4); v[1] = INFINITY; g_hash_table_insert(enc, g_strdup(e->keys[b]), v); }
                v[0] += json_num(json_get(e->items[b], "count"), 0);
                double d = json_num(json_get(e->items[b], "closest_au"), INFINITY);
                if (d < v[1]) { v[1] = d; v[2] = json_num(json_get(e->items[b], "closest_jd"), 0); }
                v[3]++;
            }
        }
        char *e = g_markup_escape_text(json_str(json_get(json_at(obs, oi), "name"), "?"), -1);
        g_string_printf(g, "<b>%s</b>: ", e);
        g_string_append_printf(g, ngettext("%d partícula", "%d partículas", (unsigned long)n), n);
        g_string_append_printf(g, ngettext(" · %d activa", " · %d activas", (unsigned long)act), act);
        g_free(e);
        if (col) g_string_append_printf(g, _(" · %d chocaron con un planeta"), col);
        if (sun) g_string_append_printf(g, _(" · %d cayeron al Sol"), sun);
        if (ej) g_string_append_printf(g, _(" · %d eyectadas"), ej);
        GHashTableIter hi;
        gpointer key, val;
        g_hash_table_iter_init(&hi, enc);
        while (g_hash_table_iter_next(&hi, &key, &val)) {
            double *v = val;
            g_string_append_printf(g, _("\n    %s: %.0f encuentros en %.0f partículas; el más cercano a %.5f ua "
                                        "(%.0f km) en el año %.2f"),
                                   body_name(key), v[0], v[3], v[1], v[1] * MC_AU_KM, 2000 + (v[2] - MC_J2000) / MC_YEAR_D);
        }
        g_hash_table_destroy(enc);
        rgb(cr, p->ink, 1);
        y += text(cr, "Sans 9.5", g->str, x, y, w, 0) + 8;
    }
    char *e = g_markup_printf_escaped("<small>%s</small>", a->sel_dir);
    rgb(cr, p->dim, 1);
    text(cr, "Sans 9", e, x, y + 6, w, 0);
    g_free(e);
    g_string_free(g, TRUE);
}

static void draw_summary(App *a, cairo_t *cr, double W, double H, const Palette *p)
{
    if (a->sel_run) { draw_run_summary(a, cr, W, p); return; }
    double x = 28, w = fmin(W - 56, 640);
    if (a->preset < 0) {
        rgb(cr, p->gold, 1);
        text(cr, "Serif Italic 15", _("Ninguna integración elegida"), x, 28, w, 0);
        rgb(cr, p->ink, 1);
        text(cr, "Sans 10", _("Elegí un objeto en la pestaña «Objetos» (a la izquierda) y armá la integración en el panel "
                              "de la derecha: clones, perturbadores, cuántos años y hacia dónde.\n\n"
                              "Los ejemplos están pensados para empezar: el paso de Apophis en 2029, el cuasisatélite "
                              "Kamoʻoalewa, la herradura de Cruithne, la resonancia 3:2 de Plutón con Neptuno."),
             x, 64, w, 0);
        return;
    }
    const McPreset *pr = &MC_PRESETS[a->preset];
    char *e = g_markup_escape_text(_(pr->label), -1);
    rgb(cr, p->gold, 1);
    text(cr, "Serif 18", e, x, 24, w, 0);
    g_free(e);
    rgb(cr, p->ink, 1);
    e = g_markup_escape_text(_(pr->about), -1);
    text(cr, "Sans 10.5", e, x, 62, w, 0);
    g_free(e);
    GString *s = g_string_new("");
    g_string_append_printf(s, _("<b>Integración sugerida</b>\n%.0f años, %d clones"), pr->years, pr->clones);
    if (pr->moon) g_string_append(s, _(", la Luna como cuerpo aparte"));
    if (!isnan(pr->ng_years)) g_string_append_printf(s, _(", fuerzas no gravitacionales durante %.0f años"), pr->ng_years);
    g_string_append(s, _("\nPerturbadores: "));
    int first = 1;
    for (int i = 0; i < MC_NPLANETS; i++)
        if (pr->planets & (1u << MC_PLANET_IDS[i])) {
            g_string_append_printf(s, "%s%s", first ? "" : ", ", _(MC_BODIES[MC_PLANET_IDS[i]].name));
            first = 0;
        }
    g_string_append_printf(s, _("\n\nLa órbita y su covarianza se bajan del SBDB del JPL (consulta «%s») al integrar."),
                           pr->query);
    rgb(cr, p->dim, 1);
    text(cr, "Sans 9.5", s->str, x, 150, w, 0);
    g_string_free(s, TRUE);
    (void)H;
}

static gboolean on_expose(GtkWidget *w, GdkEventExpose *ev, App *a)
{
    (void)ev;
    GtkAllocation al;
    gtk_widget_get_allocation(w, &al);
    cairo_t *cr = gdk_cairo_create(gtk_widget_get_window(w));
    Palette p = palette(a);
    rgb(cr, p.bg, 1);
    cairo_paint(cr);
    draw_summary(a, cr, al.width, al.height, &p);
    cairo_destroy(cr);
    return TRUE;
}

/* ---------- izquierda ---------- */

static void set_view(App *a, int v);

/* Una entrada del catálogo del MPC como objeto de la corrida nueva: los elementos osculadores del MPC, sin
 * covarianza (sin clones) y sin fuerzas no gravitacionales; para eso, «Bajar del JPL». */
static void catalog_object(const CatEntry *c, McSbdbObject *o)
{
    memset(o, 0, sizeof *o);
    snprintf(o->name, sizeof o->name, "%s", c->name);
    snprintf(o->des, sizeof o->des, "%s", c->query);
    snprintf(o->orbit_class, sizeof o->orbit_class, "%s", _("MPC, sin elipse de incertidumbre"));
    o->comet = catalog_is_comet(c->cls);
    o->orbit.epoch = c->epoch; o->orbit.q = c->q; o->orbit.e = c->e; o->orbit.tp = c->tp;
    o->orbit.node = c->node; o->orbit.peri = c->peri; o->orbit.i = c->i;
}

static void cat_add(App *a, int k, int from_jpl)
{
    int n;
    const CatEntry *cat = catalog_get(&n, NULL);
    if (!cat || k < 0 || k >= n) return;
    if (from_jpl) { rp_fetch(a, cat[k].query); return; }
    McSbdbObject o;
    catalog_object(&cat[k], &o);
    rp_add_object(a, &o);
    app_status(a, _("%s agregado con los elementos del MPC (época JD %.1f, sin elipse de incertidumbre)"), cat[k].name, cat[k].epoch);
}

static void on_object_pick(GtkTreeSelection *sel, App *a)
{
    GtkTreeModel *m;
    GtkTreeIter it;
    if (!gtk_tree_selection_get_selected(sel, &m, &it)) return;
    int k;
    gtk_tree_model_get(m, &it, OBJ_PRESET, &k, -1);
    if (k >= 0 && k < CAT_BASE) {
        rp_use_preset(a, k);
        set_view(a, PAGE_SUMMARY);
    } else if (k >= CAT_BASE) {
        int n;
        const CatEntry *c = catalog_get(&n, NULL) + (k - CAT_BASE);
        double a_ = c->e < 1 ? c->q / (1 - c->e) : NAN;
        app_status(a, _("%s · q %.4f ua · e %.4f · i %.2f° · a %.4f ua · H %.1f — doble clic: agregar a la integración nueva"),
                   c->name, c->q, c->e, c->i, a_, c->h);
    }
}

static void on_object_activate(GtkTreeView *tv, GtkTreePath *path, GtkTreeViewColumn *col, App *a)
{
    (void)col;
    GtkTreeIter it;
    int k;
    GtkTreeModel *m = gtk_tree_view_get_model(tv);
    if (!gtk_tree_model_get_iter(m, &it, path)) return;
    gtk_tree_model_get(m, &it, OBJ_PRESET, &k, -1);
    if (k >= CAT_BASE) cat_add(a, k - CAT_BASE, 0);
}

static int menu_cat;
static void on_cat_add(GtkMenuItem *mi, App *a) { (void)mi; cat_add(a, menu_cat, 0); }
static void on_cat_jpl(GtkMenuItem *mi, App *a) { (void)mi; cat_add(a, menu_cat, 1); }

static gboolean on_objects_button(GtkWidget *w, GdkEventButton *e, App *a)
{
    if (e->type != GDK_BUTTON_PRESS || e->button != 3) return FALSE;
    GtkTreePath *path;
    if (!gtk_tree_view_get_path_at_pos(GTK_TREE_VIEW(w), (int)e->x, (int)e->y, &path, NULL, NULL, NULL)) return TRUE;
    GtkTreeIter it;
    int k = -1;
    if (gtk_tree_model_get_iter(GTK_TREE_MODEL(a->objects), &it, path)) gtk_tree_model_get(GTK_TREE_MODEL(a->objects), &it, OBJ_PRESET, &k, -1);
    gtk_tree_path_free(path);
    if (k < CAT_BASE) return TRUE;
    menu_cat = k - CAT_BASE;
    static GtkWidget *menu;
    if (!menu) {
        menu = gtk_menu_new();
        GtkWidget *add = gtk_menu_item_new_with_label(_("Agregar con los elementos del MPC (sin elipse de incertidumbre)"));
        GtkWidget *jpl = gtk_menu_item_new_with_label(_("Bajar del JPL, con elipse de incertidumbre y fuerzas no gravitacionales"));
        g_signal_connect(add, "activate", G_CALLBACK(on_cat_add), a);
        g_signal_connect(jpl, "activate", G_CALLBACK(on_cat_jpl), a);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), add);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), jpl);
        gtk_widget_show_all(menu);
    }
    gtk_menu_popup(GTK_MENU(menu), NULL, NULL, NULL, NULL, e->button, e->time);
    return TRUE;
}

static int matches(const char *hay, const char *needle)
{
    if (!needle[0]) return 1;
    char *h = g_utf8_casefold(hay, -1), *n = g_utf8_casefold(needle, -1);
    int r = strstr(h, n) != NULL;
    g_free(h);
    g_free(n);
    return r;
}

/* Los objetos de una clase del catálogo, debajo de su grupo; con búsqueda, solo los que coinciden (hasta 300). */
static int fill_class(App *a, GtkTreeIter *g, int cls, const char *q)
{
    int n;
    const CatEntry *cat = catalog_get(&n, NULL);
    GtkTreeIter it;
    int shown = 0;
    for (int k = 0; k < n && shown < (q[0] ? 300 : 1000000); k++) {
        if (strcmp(cat[k].cls, CATALOG_CLASSES[cls]) || !matches(cat[k].name, q)) continue;
        char *e = isnan(cat[k].h) ? g_markup_printf_escaped("%s", cat[k].name)
                                  : g_markup_printf_escaped("%s <small><span foreground='#888'>H %.1f</span></small>", cat[k].name, cat[k].h);
        gtk_tree_store_append(a->objects, &it, g);
        gtk_tree_store_set(a->objects, &it, OBJ_TEXT, e, OBJ_PRESET, CAT_BASE + k, -1);
        g_free(e);
        shown++;
    }
    return shown;
}

/* Al abrir un grupo del catálogo todavía vacío: sus objetos. */
static gboolean on_test_expand(GtkTreeView *tv, GtkTreeIter *it, GtkTreePath *path, App *a)
{
    (void)tv; (void)path;
    int k;
    gtk_tree_model_get(GTK_TREE_MODEL(a->objects), it, OBJ_PRESET, &k, -1);
    GtkTreeIter child;
    if (k > CAT_GROUP(0) || k <= CAT_GROUP(12) || !gtk_tree_model_iter_children(GTK_TREE_MODEL(a->objects), &child, it)) return FALSE;
    int ck;
    gtk_tree_model_get(GTK_TREE_MODEL(a->objects), &child, OBJ_PRESET, &ck, -1);
    if (ck != CAT_PLACEHOLDER) return FALSE;
    GdkWindow *w = gtk_widget_get_window(a->win);
    GdkCursor *busy = gdk_cursor_new(GDK_WATCH);
    if (w) { gdk_window_set_cursor(w, busy); gdk_flush(); }
    fill_class(a, it, CAT_GROUP(0) - k, "");
    gtk_tree_store_remove(a->objects, &child);
    if (w) gdk_window_set_cursor(w, NULL);
    gdk_cursor_unref(busy);
    return FALSE;
}

static void fill_objects(App *a)
{
    const char *q = a->search_entry ? gtk_entry_get_text(GTK_ENTRY(a->search_entry)) : "";
    gtk_tree_store_clear(a->objects);
    GtkTreeIter g, it, sub;
    char s[512];
    snprintf(s, sizeof s, "<b>%s</b>", _("Ejemplos"));
    gtk_tree_store_append(a->objects, &g, NULL);
    gtk_tree_store_set(a->objects, &g, OBJ_TEXT, s, OBJ_PRESET, -1, -1);
    for (int i = 0; i < MC_NPRESETS; i++) {
        const McPreset *p = &MC_PRESETS[i];
        if (!matches(_(p->label), q) && !matches(p->query, q)) continue;
        char *e = g_markup_printf_escaped("%s\n<small>%.0f %s</small>", _(p->label), p->years, _("años"));
        gtk_tree_store_append(a->objects, &it, &g);
        gtk_tree_store_set(a->objects, &it, OBJ_TEXT, e, OBJ_PRESET, i, -1);
        g_free(e);
    }
    /* el catálogo del MPC por familias (data/catalog/mpc.txt.gz) */
    int ncat;
    const char *src;
    const CatEntry *cat = catalog_get(&ncat, &src);
    snprintf(s, sizeof s, "<b>%s</b>", _("Catálogo del MPC"));
    gtk_tree_store_append(a->objects, &g, NULL);
    gtk_tree_store_set(a->objects, &g, OBJ_TEXT, s, OBJ_PRESET, -1, -1);
    if (!cat) {
        gtk_tree_store_append(a->objects, &it, &g);
        snprintf(s, sizeof s, "<i>%s</i>", _("No está data/catalog/mpc.txt.gz"));
        gtk_tree_store_set(a->objects, &it, OBJ_TEXT, s, OBJ_PRESET, -1, -1);
    }
    for (int c = 0; cat && c < 12; c++) {
        int count = 0;
        for (int k = 0; k < ncat; k++) count += !strcmp(cat[k].cls, CATALOG_CLASSES[c]);
        if (!count) continue;
        char *e = g_markup_printf_escaped("%s <small><span foreground='#888'>%d</span></small>", catalog_class_label(CATALOG_CLASSES[c]), count);
        GtkTreeIter gc;
        gtk_tree_store_append(a->objects, &gc, &g);
        gtk_tree_store_set(a->objects, &gc, OBJ_TEXT, e, OBJ_PRESET, CAT_GROUP(c), -1);
        g_free(e);
        if (q[0]) {
            if (!fill_class(a, &gc, c, q)) gtk_tree_store_remove(a->objects, &gc);
        } else {
            gtk_tree_store_append(a->objects, &sub, &gc);
            gtk_tree_store_set(a->objects, &sub, OBJ_TEXT, "…", OBJ_PRESET, CAT_PLACEHOLDER, -1);
        }
    }
    if (cat && src && src[0]) {
        char *e = g_markup_printf_escaped("<small><span foreground='#888'>%s · %s</span></small>", src,
                                          _("doble clic: agregar; clic derecho: bajar del JPL"));
        gtk_tree_store_append(a->objects, &it, &g);
        gtk_tree_store_set(a->objects, &it, OBJ_TEXT, e, OBJ_PRESET, -1, -1);
        g_free(e);
    }
    GtkTreePath *ex = gtk_tree_path_new_from_string("0");
    gtk_tree_view_expand_row(GTK_TREE_VIEW(a->objects_view), ex, FALSE);
    gtk_tree_path_free(ex);
    ex = gtk_tree_path_new_from_string("1");
    gtk_tree_view_expand_row(GTK_TREE_VIEW(a->objects_view), ex, q[0] != 0);
    gtk_tree_path_free(ex);
}

static void on_search(GtkEditable *e, App *a) { (void)e; fill_objects(a); }

static void on_run_pick(GtkTreeSelection *sel, App *a)
{
    GtkTreeModel *m;
    GtkTreeIter it;
    if (!gtk_tree_selection_get_selected(sel, &m, &it)) return;
    char *dir = NULL;
    gtk_tree_model_get(m, &it, RUN_DIR, &dir, -1);
    if (dir) rp_select_run(a, dir);
    g_free(dir);
}

static void on_group_by(GtkComboBox *c, App *a)
{
    a->st.group_by = gtk_combo_box_get_active(c);
    settings_save(&a->st);
    rp_fill_runs(a);
}

/* ---------- acciones ---------- */

static int page_index(App *a, int v)
{
    GtkWidget *w = v == PAGE_SUMMARY ? a->summary_area : a->views.page[v];
    return gtk_notebook_page_num(GTK_NOTEBOOK(a->center_nb), w);
}

static void set_view(App *a, int v)
{
    if (v < 0 || v >= VIEW_N || !views_page_applies(&a->views, v)) return;
    a->view = v;
    int n = page_index(a, v);
    if (gtk_notebook_get_current_page(GTK_NOTEBOOK(a->center_nb)) != n) gtk_notebook_set_current_page(GTK_NOTEBOOK(a->center_nb), n);
    GtkAction *ac = gtk_action_group_get_action(a->actions, VIEW_ACTION[v]);
    if (!gtk_toggle_action_get_active(GTK_TOGGLE_ACTION(ac))) gtk_toggle_action_set_active(GTK_TOGGLE_ACTION(ac), TRUE);
}

void app_show_pages(App *a)
{
    for (int v = 1; v < VIEW_N; v++) {
        int on = views_page_applies(&a->views, v);
        if (on) gtk_widget_show(a->views.page[v]); else gtk_widget_hide(a->views.page[v]);
        gtk_action_set_visible(gtk_action_group_get_action(a->actions, VIEW_ACTION[v]), on);
    }
    if (!views_page_applies(&a->views, a->view)) set_view(a, PAGE_SUMMARY);
}

static void on_page(GtkNotebook *nb, gpointer page, guint n, App *a)
{
    (void)page;
    GtkWidget *w = gtk_notebook_get_nth_page(nb, (gint)n);
    for (int v = 0; v < VIEW_N; v++)
        if (w == (v == PAGE_SUMMARY ? a->summary_area : a->views.page[v]) && v != a->view) set_view(a, v);
}

static void act_view(GtkRadioAction *x, GtkRadioAction *cur, App *a)
{
    (void)x;
    set_view(a, gtk_radio_action_get_current_value(cur));
}

static void set_full(App *a, int on)
{
    a->full = on;
    GtkWidget *ws[] = { a->menubar, a->toolbar, a->left_box, a->right_scroll };
    for (int i = 0; i < 4; i++) {
        if (on) gtk_widget_hide(ws[i]); else gtk_widget_show(ws[i]);
    }
    if (on) gtk_window_fullscreen(GTK_WINDOW(a->win)); else gtk_window_unfullscreen(GTK_WINDOW(a->win));
}

static void act_full(GtkAction *x, App *a) { (void)x; set_full(a, !a->full); }
static void act_quit(GtkAction *x, App *a) { (void)x; (void)a; gtk_main_quit(); }
static void act_prefs(GtkAction *x, App *a) { (void)x; mc_prefs_dialog(a); }
static void act_keys(GtkAction *x, App *a) { (void)x; mc_keys_dialog(a); }
static void act_guide(GtkAction *x, App *a) { (void)x; mc_help_dialog(a); }
static void act_about(GtkAction *x, App *a) { (void)x; mc_about_dialog(a); }
static void act_refs(GtkAction *x, App *a) { (void)x; mc_refs_dialog(a); }
static void act_new(GtkAction *x, App *a)
{
    (void)x;
    gtk_notebook_set_current_page(GTK_NOTEBOOK(a->left_nb), 1);
    gtk_widget_grab_focus(a->search_entry);
}
static void act_run(GtkAction *x, App *a) { (void)x; rp_start(a); }
static void act_pause(GtkAction *x, App *a) { (void)x; rp_pause(a); }
static void act_stop(GtkAction *x, App *a) { (void)x; rp_stop(a); }

static const GtkActionEntry ACTIONS[] = {
    { "FileMenu", NULL, N_("_Archivo"), NULL, NULL, NULL },
    { "RunMenu", NULL, N_("_Integración"), NULL, NULL, NULL },
    { "ViewMenu", NULL, N_("_Ver"), NULL, NULL, NULL },
    { "EditMenu", NULL, N_("_Preferencias"), NULL, NULL, NULL },
    { "HelpMenu", NULL, N_("Ay_uda"), NULL, NULL, NULL },
    { "New", GTK_STOCK_NEW, N_("_Integración nueva…"), "<control>n", N_("Elegir un objeto para integrar"), G_CALLBACK(act_new) },
    { "Quit", NULL, N_("_Salir"), "<control>q", NULL, G_CALLBACK(act_quit) },
    { "Run", "mc-run", N_("_Integrar"), "<control>r", N_("Lanzar la integración nueva (Ctrl+R)"), G_CALLBACK(act_run) },
    { "Pause", "mc-pause", N_("_Pausa"), NULL, N_("Pausar o reanudar la integración en curso"), G_CALLBACK(act_pause) },
    { "Stop", "mc-stop", N_("_Detener"), NULL, N_("Detener la integración en curso; lo integrado queda guardado"), G_CALLBACK(act_stop) },
    { "Full", GTK_STOCK_FULLSCREEN, N_("_Pantalla completa"), "F11", N_("P o F11; Esc para salir"), G_CALLBACK(act_full) },
    { "Prefs", NULL, N_("_Preferencias…"), NULL, N_("Presentación, tema, idioma"), G_CALLBACK(act_prefs) },
    { "Guide", GTK_STOCK_HELP, N_("_Guía de uso"), NULL, NULL, G_CALLBACK(act_guide) },
    { "Keys", NULL, N_("_Teclas"), "F1", NULL, G_CALLBACK(act_keys) },
    { "Refs", NULL, N_("_Referencias y algoritmos…"), NULL, N_("Los algoritmos, fórmulas y trabajos de cada cálculo"), G_CALLBACK(act_refs) },
    { "About", NULL, N_("_Acerca de Mechanica"), NULL, NULL, G_CALLBACK(act_about) },
};

static const GtkRadioActionEntry VIEW_ACTIONS[] = {
    { "ViewSummary", "mc-summary", N_("_Resumen"), NULL, N_("Resumen de la integración (1)"), PAGE_SUMMARY },
    { "ViewPlots", "mc-plots", N_("_Gráficas"), NULL, N_("Elementos contra el tiempo (2)"), PAGE_PLOTS },
    { "ViewOrbits", "mc-orbits", N_("Ó_rbitas"), NULL, N_("Las órbitas en el espacio, animadas (3)"), PAGE_ORBITS },
    { "ViewRotating", "mc-rotating", N_("Ro_tante"), NULL, N_("3 cuerpos: el sistema que gira con el planeta, puntos de Lagrange y curvas de velocidad cero (4)"), PAGE_ROTATING },
    { "ViewResonances", "mc-resonance", N_("R_esonancias"), NULL, N_("N cuerpos: ángulos críticos y libración (5)"), PAGE_RESONANCES },
    { "ViewEncounters", "mc-encounter", N_("E_ncuentros"), NULL, N_("Encuentros cercanos con los planetas (6)"), PAGE_ENCOUNTERS },
};

static const char *UI =
    "<ui><menubar name='Menu'>"
    "<menu action='FileMenu'><menuitem action='New'/><separator/><menuitem action='Quit'/></menu>"
    "<menu action='RunMenu'><menuitem action='Run'/><menuitem action='Pause'/><menuitem action='Stop'/></menu>"
    "<menu action='ViewMenu'><menuitem action='ViewSummary'/><menuitem action='ViewPlots'/><menuitem action='ViewOrbits'/>"
    "<menuitem action='ViewRotating'/><menuitem action='ViewResonances'/><menuitem action='ViewEncounters'/><separator/>"
    "<menuitem action='Full'/></menu>"
    "<menu action='EditMenu'><menuitem action='Prefs'/></menu>"
    "<menu action='HelpMenu'><menuitem action='Guide'/><menuitem action='Keys'/><menuitem action='Refs'/><separator/><menuitem action='About'/></menu>"
    "</menubar>"
    "<toolbar name='Tools'><toolitem action='New'/><separator/><toolitem action='Run'/><toolitem action='Pause'/>"
    "<toolitem action='Stop'/><separator/><toolitem action='ViewSummary'/><toolitem action='ViewPlots'/>"
    "<toolitem action='ViewOrbits'/><toolitem action='ViewRotating'/><toolitem action='ViewResonances'/>"
    "<toolitem action='ViewEncounters'/></toolbar></ui>";

/* ---------- teclado ---------- */

static gboolean on_key(GtkWidget *w, GdkEventKey *e, App *a)
{
    (void)w;
    GtkWidget *f = gtk_window_get_focus(GTK_WINDOW(a->win));
    if (f && (GTK_IS_ENTRY(f) || GTK_IS_TEXT_VIEW(f) || GTK_IS_SPIN_BUTTON(f))) {
        if (e->keyval == GDK_Escape) { gtk_widget_grab_focus(a->center_nb); return TRUE; }
        return FALSE;   /* mientras se escribe, las letras son letras */
    }
    if (e->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK)) return FALSE;
    switch (e->keyval) {
    case GDK_1: case GDK_2: case GDK_3: case GDK_4: case GDK_5: case GDK_6: set_view(a, (int)(e->keyval - GDK_1)); return TRUE;
    case GDK_slash:
        gtk_notebook_set_current_page(GTK_NOTEBOOK(a->left_nb), 1);
        gtk_widget_grab_focus(a->search_entry);
        return TRUE;
    case GDK_p: case GDK_P: set_full(a, !a->full); return TRUE;
    case GDK_Escape: if (a->full) set_full(a, 0); return TRUE;
    default: return FALSE;
    }
}

/* ---------- construcción ---------- */

GtkWidget *app_frame(const char *title, GtkWidget *child)
{
    GtkWidget *f = gtk_frame_new(title);
    if (GTK_IS_CONTAINER(child)) gtk_container_set_border_width(GTK_CONTAINER(child), 4);
    else if (GTK_IS_MISC(child)) gtk_misc_set_padding(GTK_MISC(child), 4, 4);
    gtk_container_add(GTK_CONTAINER(f), child);
    return f;
}

GtkWidget *app_small_label(const char *markup)
{
    GtkWidget *l = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(l), markup);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_widget_set_size_request(l, 240, -1);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0);
    return l;
}

static GtkWidget *tree(GtkTreeStore *store, int col)
{
    GtkWidget *tv = gtk_tree_view_new_with_model(GTK_TREE_MODEL(store));
    gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(tv), FALSE);
    GtkCellRenderer *r = gtk_cell_renderer_text_new();
    g_object_set(r, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
    gtk_tree_view_append_column(GTK_TREE_VIEW(tv), gtk_tree_view_column_new_with_attributes("", r, "markup", col, NULL));
    return tv;
}

static GtkWidget *scrolled(GtkWidget *child)
{
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(sc), child);
    return sc;
}

static void build_left(App *a)
{
    a->left_nb = gtk_notebook_new();
    gtk_widget_set_size_request(a->left_nb, 210, -1);

    GtkWidget *rbox = gtk_vbox_new(FALSE, 2);
    GtkWidget *gh = gtk_hbox_new(FALSE, 4);
    gtk_box_pack_start(GTK_BOX(gh), gtk_label_new(_("Agrupar:")), FALSE, FALSE, 2);
    a->group_combo = gtk_combo_box_new_text();
    gtk_combo_box_append_text(GTK_COMBO_BOX(a->group_combo), _("por objeto"));
    gtk_combo_box_append_text(GTK_COMBO_BOX(a->group_combo), _("por familia"));
    gtk_combo_box_append_text(GTK_COMBO_BOX(a->group_combo), _("por fecha"));
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->group_combo), a->st.group_by);
    gtk_widget_set_can_focus(a->group_combo, FALSE);
    g_signal_connect(a->group_combo, "changed", G_CALLBACK(on_group_by), a);
    gtk_box_pack_start(GTK_BOX(gh), a->group_combo, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(rbox), gh, FALSE, FALSE, 2);
    a->runs = gtk_tree_store_new(RUN_N, G_TYPE_STRING, G_TYPE_STRING);
    a->runs_view = tree(a->runs, RUN_TEXT);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(a->runs_view)), "changed", G_CALLBACK(on_run_pick), a);
    rp_runs_connect(a);
    gtk_widget_set_tooltip_text(a->runs_view, _("Clic derecho: abrir la carpeta o borrar la integración (también Supr)"));
    gtk_box_pack_start(GTK_BOX(rbox), scrolled(a->runs_view), TRUE, TRUE, 0);
    gtk_notebook_append_page(GTK_NOTEBOOK(a->left_nb), rbox, gtk_label_new(_("Integraciones")));

    GtkWidget *obox = gtk_vbox_new(FALSE, 2);
    a->search_entry = gtk_entry_new();
    gtk_widget_set_tooltip_text(a->search_entry, _("Buscar por nombre o número (/)"));
    g_signal_connect(a->search_entry, "changed", G_CALLBACK(on_search), a);
    gtk_box_pack_start(GTK_BOX(obox), a->search_entry, FALSE, FALSE, 2);
    a->objects = gtk_tree_store_new(OBJ_N, G_TYPE_STRING, G_TYPE_INT);
    a->objects_view = tree(a->objects, OBJ_TEXT);
    gtk_tree_view_set_level_indentation(GTK_TREE_VIEW(a->objects_view), 4);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(a->objects_view)), "changed", G_CALLBACK(on_object_pick), a);
    g_signal_connect(a->objects_view, "row-activated", G_CALLBACK(on_object_activate), a);
    g_signal_connect(a->objects_view, "test-expand-row", G_CALLBACK(on_test_expand), a);
    g_signal_connect(a->objects_view, "button-press-event", G_CALLBACK(on_objects_button), a);
    gtk_box_pack_start(GTK_BOX(obox), scrolled(a->objects_view), TRUE, TRUE, 0);
    gtk_notebook_append_page(GTK_NOTEBOOK(a->left_nb), obox, gtk_label_new(_("Objetos")));
    /* abajo, la actividad del procesador */
    a->left_box = gtk_vbox_new(FALSE, 3);
    gtk_box_pack_start(GTK_BOX(a->left_box), a->left_nb, TRUE, TRUE, 0);
    GtkWidget *cf = gtk_frame_new(NULL);
    gtk_frame_set_shadow_type(GTK_FRAME(cf), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(cf), cpugraph_new());
    gtk_box_pack_start(GTK_BOX(a->left_box), app_frame(_("Procesador"), cf), FALSE, FALSE, 0);
}

static void build_center(App *a)
{
    a->center_nb = gtk_notebook_new();
    gtk_widget_set_can_focus(a->center_nb, TRUE);
    a->summary_area = gtk_drawing_area_new();
    g_signal_connect(a->summary_area, "expose-event", G_CALLBACK(on_expose), a);
    views_build(&a->views);
    a->views.page[PAGE_SUMMARY] = a->summary_area;
    for (int i = 0; i < VIEW_N; i++)
        gtk_notebook_append_page(GTK_NOTEBOOK(a->center_nb), a->views.page[i], gtk_label_new(_(VIEW_NAMES[i])));
    g_signal_connect(a->center_nb, "switch-page", G_CALLBACK(on_page), a);
}

static void build(App *a)
{
    a->win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(a->win), "Sculptor Mechanica");
    /* 1240 × 800, o más alta si la pantalla da */
    GdkScreen *scr = gdk_screen_get_default();
    int sw = gdk_screen_get_width(scr), sh = gdk_screen_get_height(scr);
    int ww = sw > 1280 ? 1240 : sw - 40, wh = (int)(sh * 0.86);
    if (wh < 800) wh = sh > 860 ? 800 : sh - 60;
    gtk_window_set_default_size(GTK_WINDOW(a->win), ww, wh);
    g_signal_connect(a->win, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(a->win, "key-press-event", G_CALLBACK(on_key), a);

    mc_icons_init();
    a->actions = gtk_action_group_new("main");
    gtk_action_group_set_translation_domain(a->actions, GETTEXT_PACKAGE);
    gtk_action_group_add_actions(a->actions, ACTIONS, G_N_ELEMENTS(ACTIONS), a);
    gtk_action_group_add_radio_actions(a->actions, VIEW_ACTIONS, G_N_ELEMENTS(VIEW_ACTIONS), PAGE_SUMMARY,
                                       G_CALLBACK(act_view), a);
    a->ui = gtk_ui_manager_new();
    gtk_ui_manager_insert_action_group(a->ui, a->actions, 0);
    gtk_ui_manager_add_ui_from_string(a->ui, UI, -1, NULL);
    gtk_window_add_accel_group(GTK_WINDOW(a->win), gtk_ui_manager_get_accel_group(a->ui));
    /* Etiquetas cortas para la barra. */
    static const char *SHORT[][2] = { { "New", N_("Nueva") }, { "Run", N_("Integrar") }, { "Pause", N_("Pausa") },
                                      { "Stop", N_("Detener") }, { "ViewSummary", N_("Resumen") },
                                      { "ViewPlots", N_("Gráficas") }, { "ViewOrbits", N_("Órbitas") },
                                      { "ViewRotating", N_("Rotante") }, { "ViewResonances", N_("Resonancias") },
                                      { "ViewEncounters", N_("Encuentros") } };
    for (size_t i = 0; i < G_N_ELEMENTS(SHORT); i++)
        gtk_action_set_short_label(gtk_action_group_get_action(a->actions, SHORT[i][0]), _(SHORT[i][1]));

    GtkWidget *vbox = gtk_vbox_new(FALSE, 0);
    gtk_container_add(GTK_CONTAINER(a->win), vbox);
    a->menubar = gtk_ui_manager_get_widget(a->ui, "/Menu");
    a->toolbar = gtk_ui_manager_get_widget(a->ui, "/Tools");
    sculptor_toolbar_apply(a->toolbar, 0);   /* 20 px, solo íconos: criterio de la familia */
    gtk_box_pack_start(GTK_BOX(vbox), a->menubar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), a->toolbar, FALSE, FALSE, 0);

    a->paned_l = gtk_hpaned_new();
    gtk_box_pack_start(GTK_BOX(vbox), a->paned_l, TRUE, TRUE, 0);
    build_left(a);
    gtk_paned_pack1(GTK_PANED(a->paned_l), a->left_box, FALSE, FALSE);
    a->paned_r = gtk_hpaned_new();
    gtk_paned_pack2(GTK_PANED(a->paned_l), a->paned_r, TRUE, FALSE);
    build_center(a);
    gtk_paned_pack1(GTK_PANED(a->paned_r), a->center_nb, TRUE, FALSE);
    rp_build_right(a);
    gtk_paned_pack2(GTK_PANED(a->paned_r), a->right_scroll, FALSE, FALSE);
    rp_build_bottom(a);
    gtk_box_pack_start(GTK_BOX(vbox), a->bottom, FALSE, FALSE, 0);
    a->statusbar = gtk_statusbar_new();
    gtk_box_pack_start(GTK_BOX(vbox), a->statusbar, FALSE, FALSE, 0);
    gtk_paned_set_position(GTK_PANED(a->paned_l), 220);
}

/* ---------- main ---------- */

int main(int argc, char **argv)
{
    sas_crash_handler("mechanica"); /* Windows: si se cae, dice dónde */
    sas_args_utf8(&argc, &argv);      /* Windows: los nombres de archivo con tildes, en UTF-8 */
    i18n_init(LOCALEDIR);
    for (int i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--data")) mc_set_data_dir(argv[i + 1]);
    if (mc_cli_wants(argc, argv)) { sas_attach_console(); return mc_cli_run(argc, argv); }

    App *a = g_new0(App, 1);
    a->preset = -1;
    settings_load(&a->st);
    gtk_init(&argc, &argv);
    app_icon_init();                 /* antes de la primera ventana, la presentación incluida */
    {
        char **def = gtk_rc_get_default_files();
        for (int i = 0; def && def[i] && i < 8; i++) snprintf(a->rc_default[a->n_rc_default++], 512, "%s", def[i]);
    }
    app_apply_theme(a);
    const SplashText st = { "Mechanica", "Dynamics and integration of 2, 3 and N bodies: orbital evolution and visualisation", MC_VERSION };
    if (a->st.splash) splash_show(splash_png, sizeof splash_png, &st);
    splash_step(0.3, _("Leyendo las integraciones…"));
    splash_step(0.6, _("Armando la ventana…"));
    build(a);
    fill_objects(a);
    rp_fill_runs(a);
    rp_fill(a);
    splash_close();
    gtk_widget_show_all(a->win);
    app_show_pages(a);
    gtk_widget_grab_focus(a->center_nb);
    app_status(a, _("Mechanica %s — F1 muestra las teclas"),
           MC_VERSION);
    /* «mechanica CARPETA»: abre esa corrida */
    for (int i = 1; i < argc; i++) {
        char *rj = g_build_filename(argv[i], "run.json", NULL);
        if (argv[i][0] != '-' && g_file_test(rj, G_FILE_TEST_IS_REGULAR)) {
            char *abs = realpath(argv[i], NULL);
            rp_select_run(a, abs ? abs : argv[i]);
            free(abs);
        }
        g_free(rj);
    }
    for (int i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--view")) set_view(a, atoi(argv[i + 1]) - 1);
        else if (!strcmp(argv[i], "--example")) {
            for (int k = 0; k < MC_NPRESETS; k++)
                if (!strcmp(MC_PRESETS[k].query, argv[i + 1])) {
                    gtk_notebook_set_current_page(GTK_NOTEBOOK(a->left_nb), 1);
                    rp_use_preset(a, k);
                }
        }
    gtk_main();
    views_stop(&a->views);
    rp_store(a);
    settings_save(&a->st);
    rp_quit(a);
    return 0;
}
