/* Mechanica — ventana principal.
 * Copyright (C) 2026 Sculptor Astro Soft.
 *
 * Izquierda: «Corridas» (una ficha por integración) y «Objetos» (ejemplos, catálogo del MPC, órbitas propias).
 * Centro: los resultados en cinco pestañas: Resumen, Gráficas, Órbitas, Resonancias y Encuentros.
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
#include "../core/consts.h"
#include "../core/presets.h"

#include <gdk/gdkkeysyms.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const int MC_PLANET_IDS[MC_NPLANETS] = { MC_MERCURY, MC_VENUS, MC_EARTH, MC_MARS, MC_JUPITER, MC_SATURN, MC_URANUS,
                                         MC_NEPTUNE };
/* Semiejes medios (au), solo para el esquema de la vista Órbitas mientras no hay corrida. */
static const double MEAN_A[MC_NPLANETS] = { 0.387, 0.723, 1.000, 1.524, 5.203, 9.537, 19.19, 30.07 };

enum { OBJ_TEXT, OBJ_PRESET, OBJ_N };       /* OBJ_PRESET: índice del ejemplo, −1 los grupos */
enum { RUN_TEXT, RUN_DIR, RUN_N };

static const char *VIEW_NAMES[VIEW_N] = { N_("Resumen"), N_("Gráficas"), N_("Órbitas"), N_("Resonancias"),
                                          N_("Encuentros") };

/* Lo que todavía no está, y en qué versión llega (la hoja de ruta de docs/DISENO.md). */
static const char *VIEW_LATER[VIEW_N] = {
    NULL,
    N_("Las gráficas apiladas de los elementos contra el tiempo, con los clones en línea fina y el objeto nominal "
       "grueso, llegan con el motor en la 0.1."),
    N_("El visor con deslizador de tiempo, animación y vector al perihelio llega en la 0.2."),
    N_("El ángulo crítico σ contra el tiempo y los planos a–e, a–i y a–q con las resonancias llegan en la 0.2."),
    N_("Cada encuentro con las dos órbitas en ese momento y el camino alrededor del planeta llega en la 0.2."),
};

/* ---------- utilidades ---------- */

static void status(App *a, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void status(App *a, const char *fmt, ...)
{
    char s[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s, sizeof s, fmt, ap);
    va_end(ap);
    gtk_statusbar_pop(GTK_STATUSBAR(a->statusbar), 1);
    gtk_statusbar_push(GTK_STATUSBAR(a->statusbar), 1, s);
}

static void redraw(App *a)
{
    for (int i = 0; i < VIEW_N; i++)
        if (a->areas[i]) gtk_widget_queue_draw(a->areas[i]);
}

/* ---------- tema ---------- */

void app_apply_theme(App *a)
{
    char **files = g_new0(char *, a->n_rc_default + 3);
    int k = 0;
    for (int i = 0; i < a->n_rc_default; i++) files[k++] = g_strdup(a->rc_default[i]);
    if (a->st.classic_theme) files[k++] = g_build_filename(app_datadir(), "themes", "classic.gtkrc", NULL);
    if (a->st.night) files[k++] = g_build_filename(app_datadir(), "themes", "night.gtkrc", NULL);
    gtk_rc_set_default_files(files);
    gtk_rc_reparse_all_for_settings(gtk_settings_get_default(), TRUE);
    gtk_rc_reset_styles(gtk_settings_get_default());
    g_strfreev(files);
    if (a->toolbar) sculptor_toolbar_apply(a->toolbar, a->st.night);
    redraw(a);
}

/* ---------- dibujo de las vistas ---------- */

typedef struct { double bg[3], ink[3], dim[3], gold[3]; } Palette;

static Palette palette(App *a)
{
    Palette p;
    if (a->st.night) {
        p = (Palette){ { 0.03, 0, 0 }, { 0.75, 0.05, 0.05 }, { 0.38, 0.02, 0.02 }, { 0.85, 0.1, 0.08 } };
    } else {
        p = (Palette){ { 0.043, 0.071, 0.125 }, { 0.92, 0.92, 0.9 }, { 0.5, 0.53, 0.6 }, { 0.85, 0.69, 0.33 } };
    }
    return p;
}

static void rgb(cairo_t *cr, const double c[3], double alpha) { cairo_set_source_rgba(cr, c[0], c[1], c[2], alpha); }

static void text(cairo_t *cr, const char *font, const char *markup, double x, double y, double w, int center)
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
    pango_font_description_free(fd);
    g_object_unref(ly);
}

/* El esquema de las órbitas de los planetas elegidos, en escala de raíz cuadrada para que entren de Mercurio a
 * Neptuno. Es lo que se ve hasta que haya una corrida. */
static void draw_orbits(App *a, cairo_t *cr, double W, double H, const Palette *p)
{
    double cx = W / 2, cy = H / 2, R = fmin(W, H) / 2 - 30;
    double k = R / sqrt(MEAN_A[MC_NPLANETS - 1]);
    cairo_set_line_width(cr, 1);
    for (int i = 0; i < MC_NPLANETS; i++) {
        int on = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->pert[i]));
        double r = k * sqrt(MEAN_A[i]);
        rgb(cr, on ? p->gold : p->dim, on ? 0.9 : 0.5);
        if (!on) { double d[2] = { 2, 3 }; cairo_set_dash(cr, d, 2, 0); }
        cairo_new_path(cr);
        cairo_arc(cr, cx, cy, r, 0, 2 * M_PI);
        cairo_stroke(cr);
        cairo_set_dash(cr, NULL, 0, 0);
        double ang = -0.6 - 0.35 * i;
        double px = cx + r * cos(ang), py = cy + r * sin(ang);
        rgb(cr, on ? p->ink : p->dim, 1);
        cairo_new_path(cr);
        cairo_arc(cr, px, py, on ? 3 : 2, 0, 2 * M_PI);
        cairo_fill(cr);
        char *e = g_markup_escape_text(_(MC_BODIES[MC_PLANET_IDS[i]].name), -1);
        text(cr, "Sans 8.5", e, px + 5, py - 6, 0, 0);
        g_free(e);
    }
    rgb(cr, p->gold, 1);
    cairo_new_path(cr);
    cairo_arc(cr, cx, cy, 4, 0, 2 * M_PI);
    cairo_fill(cr);
    rgb(cr, p->dim, 1);
    char s[256];
    snprintf(s, sizeof s, "<small>%s</small>", _("Escala de raíz cuadrada de la distancia; en línea punteada, los "
                                                  "planetas que no se integran."));
    text(cr, "Sans 9", s, 12, H - 24, W - 24, 0);
}

static void draw_summary(App *a, cairo_t *cr, double W, double H, const Palette *p)
{
    double x = 28, w = fmin(W - 56, 640);
    if (a->preset < 0) {
        rgb(cr, p->gold, 1);
        text(cr, "Serif Italic 15", _("Ninguna corrida elegida"), x, 28, w, 0);
        rgb(cr, p->ink, 1);
        text(cr, "Sans 10", _("Elegí un objeto en la pestaña «Objetos» (a la izquierda) y armá la corrida en el panel "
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
    g_string_append_printf(s, _("<b>Corrida sugerida</b>\n%.0f años, %d clones"), pr->years, pr->clones);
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
    int view = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w), "view"));
    GtkAllocation al;
    gtk_widget_get_allocation(w, &al);
    double W = al.width, H = al.height;
    cairo_t *cr = gdk_cairo_create(gtk_widget_get_window(w));
    Palette p = palette(a);
    rgb(cr, p.bg, 1);
    cairo_paint(cr);
    if (view == VIEW_SUMMARY) draw_summary(a, cr, W, H, &p);
    else if (view == VIEW_ORBITS) draw_orbits(a, cr, W, H, &p);
    if (VIEW_LATER[view]) {
        char *e = g_markup_escape_text(_(VIEW_LATER[view]), -1);
        double tw = fmin(W - 80, 460);
        rgb(cr, view == VIEW_ORBITS ? p.dim : p.ink, view == VIEW_ORBITS ? 1 : 0.8);
        text(cr, view == VIEW_ORBITS ? "Sans 9" : "Sans 10.5", e, (W - tw) / 2, view == VIEW_ORBITS ? 12 : H / 2 - 30,
             tw, 1);
        g_free(e);
    }
    cairo_destroy(cr);
    return TRUE;
}

/* ---------- corrida nueva ---------- */

static void update_run_panel(App *a)
{
    int clones = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->clones_check));
    gtk_widget_set_sensitive(a->clones_spin, clones);
    if (a->preset >= 0) {
        char *e = g_markup_printf_escaped("<b>%s</b>\n<small>SBDB: %s</small>", _(MC_PRESETS[a->preset].label),
                                          MC_PRESETS[a->preset].query);
        gtk_label_set_markup(GTK_LABEL(a->obj_label), e);
        g_free(e);
    } else gtk_label_set_markup(GTK_LABEL(a->obj_label), _("<i>Ninguno: elegilo en «Objetos»</i>"));
}

static void store_run_settings(App *a)
{
    Settings *s = &a->st;
    s->clones_on = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->clones_check));
    s->nclones = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(a->clones_spin));
    s->years = gtk_spin_button_get_value(GTK_SPIN_BUTTON(a->years_spin));
    s->backward = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->back_radio));
    s->perturbers = 0;
    for (int i = 0; i < MC_NPLANETS; i++)
        if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->pert[i]))) s->perturbers |= 1u << MC_PLANET_IDS[i];
    s->moon_apart = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->moon_check));
    int n = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(a->threads_spin));
    s->threads = n == (int)g_get_num_processors() ? 0 : n;
}

static void on_run_changed(GtkWidget *w, App *a)
{
    (void)w;
    if (a->filling) return;
    store_run_settings(a);
    update_run_panel(a);
    redraw(a);
}

static void fill_run_panel(App *a)
{
    a->filling = 1;
    Settings *s = &a->st;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->clones_check), s->clones_on);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->clones_spin), s->nclones);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->years_spin), s->years);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(s->backward ? a->back_radio : a->fwd_radio), TRUE);
    for (int i = 0; i < MC_NPLANETS; i++)
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->pert[i]), (s->perturbers >> MC_PLANET_IDS[i]) & 1);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->moon_check), s->moon_apart);
    int ncpu = (int)g_get_num_processors();
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->threads_spin), s->threads > 0 && s->threads < ncpu ? s->threads : ncpu);
    a->filling = 0;
    update_run_panel(a);
}

/* Al elegir un ejemplo, la corrida nueva toma lo que sugiere. */
static void use_preset(App *a, int k)
{
    a->preset = k;
    if (k >= 0) {
        const McPreset *p = &MC_PRESETS[k];
        a->st.years = p->years;
        a->st.clones_on = p->clones > 0;
        if (p->clones > 0) a->st.nclones = p->clones;
        a->st.perturbers = p->planets;
        a->st.moon_apart = p->moon;
        a->st.backward = 0;
        status(a, _("%s: %.0f años, %d clones — la corrida nueva está a la derecha"), _(p->label), p->years, p->clones);
    }
    fill_run_panel(a);
    redraw(a);
}

/* ---------- izquierda ---------- */

static void on_object_pick(GtkTreeSelection *sel, App *a)
{
    GtkTreeModel *m;
    GtkTreeIter it;
    if (!gtk_tree_selection_get_selected(sel, &m, &it)) return;
    int k;
    gtk_tree_model_get(m, &it, OBJ_PRESET, &k, -1);
    if (k >= 0) {
        use_preset(a, k);
        gtk_notebook_set_current_page(GTK_NOTEBOOK(a->center_nb), VIEW_SUMMARY);
    }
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
    /* El catálogo del MPC por familias y las órbitas propias llegan en la 0.2. */
    static const char *AST[] = { N_("Cercanos a la Tierra (NEO)"), N_("Hungarias"), N_("Cinturón principal, brillantes"),
                                 N_("Hildas"), N_("Troyanos de Júpiter"), N_("Centauros"), N_("Transneptunianos") };
    static const char *COM[] = { N_("Familia de Júpiter"), N_("Tipo Encke"), N_("Tipo Halley"), N_("Largo período"),
                                 N_("Hiperbólicos") };
    snprintf(s, sizeof s, "<b>%s</b> <small>(0.2)</small>", _("Catálogo del MPC"));
    gtk_tree_store_append(a->objects, &g, NULL);
    gtk_tree_store_set(a->objects, &g, OBJ_TEXT, s, OBJ_PRESET, -1, -1);
    GtkTreeIter ga, gc;
    gtk_tree_store_append(a->objects, &ga, &g);
    gtk_tree_store_set(a->objects, &ga, OBJ_TEXT, _("Asteroides"), OBJ_PRESET, -1, -1);
    for (size_t i = 0; i < G_N_ELEMENTS(AST); i++) {
        gtk_tree_store_append(a->objects, &sub, &ga);
        snprintf(s, sizeof s, "<span foreground='#888'>%s</span>", _(AST[i]));
        gtk_tree_store_set(a->objects, &sub, OBJ_TEXT, s, OBJ_PRESET, -1, -1);
    }
    gtk_tree_store_append(a->objects, &gc, &g);
    gtk_tree_store_set(a->objects, &gc, OBJ_TEXT, _("Cometas"), OBJ_PRESET, -1, -1);
    for (size_t i = 0; i < G_N_ELEMENTS(COM); i++) {
        gtk_tree_store_append(a->objects, &sub, &gc);
        snprintf(s, sizeof s, "<span foreground='#888'>%s</span>", _(COM[i]));
        gtk_tree_store_set(a->objects, &sub, OBJ_TEXT, s, OBJ_PRESET, -1, -1);
    }
    snprintf(s, sizeof s, "<b>%s</b> <small>(0.2)</small>", _("Órbitas propias"));
    gtk_tree_store_append(a->objects, &g, NULL);
    gtk_tree_store_set(a->objects, &g, OBJ_TEXT, s, OBJ_PRESET, -1, -1);
    gtk_tree_view_expand_all(GTK_TREE_VIEW(a->objects_view));
    GtkTreePath *cat = gtk_tree_path_new_from_string("1");
    gtk_tree_view_collapse_row(GTK_TREE_VIEW(a->objects_view), cat);
    gtk_tree_path_free(cat);
}

static void on_search(GtkEditable *e, App *a) { (void)e; fill_objects(a); }

/* Las fichas de las corridas: una carpeta por corrida en ~/.local/share/mechanica/runs. */
static void fill_runs(App *a)
{
    gtk_tree_store_clear(a->runs);
    GtkTreeIter it;
    char *dir = g_build_filename(mc_data_dir(), "runs", NULL);
    GDir *d = g_dir_open(dir, 0, NULL);
    int n = 0;
    if (d) {
        const char *name;
        while ((name = g_dir_read_name(d))) {
            char *full = g_build_filename(dir, name, NULL);
            if (g_file_test(full, G_FILE_TEST_IS_DIR)) {
                char *e = g_markup_escape_text(name, -1);
                gtk_tree_store_append(a->runs, &it, NULL);
                gtk_tree_store_set(a->runs, &it, RUN_TEXT, e, RUN_DIR, full, -1);
                g_free(e);
                n++;
            }
            g_free(full);
        }
        g_dir_close(d);
    }
    if (!n) {
        char s[512];
        snprintf(s, sizeof s, "<i>%s</i>\n<small>%s</small>", _("Todavía no hay corridas."),
                 _("Cada integración tendrá acá su ficha, con una miniatura de la órbita."));
        gtk_tree_store_append(a->runs, &it, NULL);
        gtk_tree_store_set(a->runs, &it, RUN_TEXT, s, RUN_DIR, NULL, -1);
    }
    g_free(dir);
}

static void on_group_by(GtkComboBox *c, App *a)
{
    a->st.group_by = gtk_combo_box_get_active(c);
    settings_save(&a->st);
    fill_runs(a);
}

/* ---------- acciones ---------- */

static void set_view(App *a, int v)
{
    if (v < 0 || v >= VIEW_N) return;
    a->view = v;
    gtk_notebook_set_current_page(GTK_NOTEBOOK(a->center_nb), v);
    static const char *NAMES[VIEW_N] = { "ViewSummary", "ViewPlots", "ViewOrbits", "ViewResonances", "ViewEncounters" };
    GtkAction *ac = gtk_action_group_get_action(a->actions, NAMES[v]);
    if (!gtk_toggle_action_get_active(GTK_TOGGLE_ACTION(ac))) gtk_toggle_action_set_active(GTK_TOGGLE_ACTION(ac), TRUE);
}

static void on_page(GtkNotebook *nb, gpointer page, guint n, App *a)
{
    (void)nb; (void)page;
    if ((int)n != a->view) set_view(a, (int)n);
}

static void act_view(GtkRadioAction *x, GtkRadioAction *cur, App *a)
{
    (void)x;
    set_view(a, gtk_radio_action_get_current_value(cur));
}

static void set_full(App *a, int on)
{
    a->full = on;
    GtkWidget *ws[] = { a->menubar, a->toolbar, a->left_nb, a->right_scroll };
    for (int i = 0; i < 4; i++) {
        if (on) gtk_widget_hide(ws[i]); else gtk_widget_show(ws[i]);
    }
    if (on) gtk_window_fullscreen(GTK_WINDOW(a->win)); else gtk_window_unfullscreen(GTK_WINDOW(a->win));
}

static void act_full(GtkAction *x, App *a) { (void)x; set_full(a, !a->full); }
static void act_quit(GtkAction *x, App *a) { (void)x; (void)a; gtk_main_quit(); }
static void act_prefs(GtkAction *x, App *a) { (void)x; mc_prefs_dialog(a); }
static void act_keys(GtkAction *x, App *a) { (void)x; mc_keys_dialog(a); }
static void act_about(GtkAction *x, App *a) { (void)x; mc_about_dialog(a); }
static void act_new(GtkAction *x, App *a)
{
    (void)x;
    gtk_notebook_set_current_page(GTK_NOTEBOOK(a->left_nb), 1);
    gtk_widget_grab_focus(a->search_entry);
}
static void act_run(GtkAction *x, App *a) { (void)x; (void)a; }

static void act_night(GtkToggleAction *t, App *a)
{
    a->st.night = gtk_toggle_action_get_active(t);
    settings_save(&a->st);
    app_apply_theme(a);
}

static const GtkActionEntry ACTIONS[] = {
    { "FileMenu", NULL, N_("_Archivo"), NULL, NULL, NULL },
    { "RunMenu", NULL, N_("_Corrida"), NULL, NULL, NULL },
    { "ViewMenu", NULL, N_("_Ver"), NULL, NULL, NULL },
    { "EditMenu", NULL, N_("_Preferencias"), NULL, NULL, NULL },
    { "HelpMenu", NULL, N_("Ay_uda"), NULL, NULL, NULL },
    { "New", GTK_STOCK_NEW, N_("_Corrida nueva…"), "<control>n", N_("Elegir un objeto para integrar"), G_CALLBACK(act_new) },
    { "Quit", NULL, N_("_Salir"), "<control>q", NULL, G_CALLBACK(act_quit) },
    { "Run", "mc-run", N_("_Integrar"), "<control>r", N_("Integrar la corrida nueva (llega con el motor)"), G_CALLBACK(act_run) },
    { "Pause", "mc-pause", N_("_Pausa"), NULL, N_("Pausar la corrida en curso"), G_CALLBACK(act_run) },
    { "Stop", "mc-stop", N_("_Detener"), NULL, N_("Detener la corrida en curso"), G_CALLBACK(act_run) },
    { "Full", GTK_STOCK_FULLSCREEN, N_("_Pantalla completa"), "F11", N_("P o F11; Esc para salir"), G_CALLBACK(act_full) },
    { "Prefs", NULL, N_("_Preferencias…"), NULL, N_("Presentación, tema, idioma"), G_CALLBACK(act_prefs) },
    { "Keys", NULL, N_("_Teclas"), "F1", NULL, G_CALLBACK(act_keys) },
    { "About", NULL, N_("_Acerca de Mechanica"), NULL, NULL, G_CALLBACK(act_about) },
};

static const GtkToggleActionEntry TOGGLE_ACTIONS[] = {
    { "Night", "mc-night", N_("Visión _nocturna"), "F12", N_("Rojo sobre negro (V o F12)"), G_CALLBACK(act_night), FALSE },
};

static const GtkRadioActionEntry VIEW_ACTIONS[] = {
    { "ViewSummary", "mc-summary", N_("_Resumen"), NULL, N_("Resumen de la corrida (1)"), VIEW_SUMMARY },
    { "ViewPlots", "mc-plots", N_("_Gráficas"), NULL, N_("Elementos contra el tiempo (2)"), VIEW_PLOTS },
    { "ViewOrbits", "mc-orbits", N_("Ó_rbitas"), NULL, N_("Las órbitas en el espacio (3)"), VIEW_ORBITS },
    { "ViewResonances", "mc-resonance", N_("R_esonancias"), NULL, N_("Ángulos críticos y libración (4)"), VIEW_RESONANCES },
    { "ViewEncounters", "mc-encounter", N_("E_ncuentros"), NULL, N_("Encuentros cercanos con los planetas (5)"), VIEW_ENCOUNTERS },
};

static const char *UI =
    "<ui><menubar name='Menu'>"
    "<menu action='FileMenu'><menuitem action='New'/><separator/><menuitem action='Quit'/></menu>"
    "<menu action='RunMenu'><menuitem action='Run'/><menuitem action='Pause'/><menuitem action='Stop'/></menu>"
    "<menu action='ViewMenu'><menuitem action='ViewSummary'/><menuitem action='ViewPlots'/><menuitem action='ViewOrbits'/>"
    "<menuitem action='ViewResonances'/><menuitem action='ViewEncounters'/><separator/>"
    "<menuitem action='Night'/><menuitem action='Full'/></menu>"
    "<menu action='EditMenu'><menuitem action='Prefs'/></menu>"
    "<menu action='HelpMenu'><menuitem action='Keys'/><menuitem action='About'/></menu>"
    "</menubar>"
    "<toolbar name='Tools'><toolitem action='New'/><separator/><toolitem action='Run'/><toolitem action='Pause'/>"
    "<toolitem action='Stop'/><separator/><toolitem action='ViewSummary'/><toolitem action='ViewPlots'/>"
    "<toolitem action='ViewOrbits'/><toolitem action='ViewResonances'/><toolitem action='ViewEncounters'/>"
    "<separator/><toolitem action='Night'/></toolbar></ui>";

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
    case GDK_1: case GDK_2: case GDK_3: case GDK_4: case GDK_5: set_view(a, (int)(e->keyval - GDK_1)); return TRUE;
    case GDK_slash:
        gtk_notebook_set_current_page(GTK_NOTEBOOK(a->left_nb), 1);
        gtk_widget_grab_focus(a->search_entry);
        return TRUE;
    case GDK_p: case GDK_P: set_full(a, !a->full); return TRUE;
    case GDK_Escape: if (a->full) set_full(a, 0); return TRUE;
    case GDK_v: case GDK_V: {
        GtkAction *ac = gtk_action_group_get_action(a->actions, "Night");
        gtk_toggle_action_set_active(GTK_TOGGLE_ACTION(ac), !gtk_toggle_action_get_active(GTK_TOGGLE_ACTION(ac)));
        return TRUE;
    }
    default: return FALSE;
    }
}

/* ---------- construcción ---------- */

static GtkWidget *frame_box(const char *title, GtkWidget *child)
{
    GtkWidget *f = gtk_frame_new(title);
    if (GTK_IS_CONTAINER(child)) gtk_container_set_border_width(GTK_CONTAINER(child), 4);
    else if (GTK_IS_MISC(child)) gtk_misc_set_padding(GTK_MISC(child), 4, 4);
    gtk_container_add(GTK_CONTAINER(f), child);
    return f;
}

static GtkWidget *small_label(const char *markup)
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
    gtk_box_pack_start(GTK_BOX(rbox), scrolled(a->runs_view), TRUE, TRUE, 0);
    gtk_notebook_append_page(GTK_NOTEBOOK(a->left_nb), rbox, gtk_label_new(_("Corridas")));

    GtkWidget *obox = gtk_vbox_new(FALSE, 2);
    a->search_entry = gtk_entry_new();
    gtk_widget_set_tooltip_text(a->search_entry, _("Buscar por nombre o número (/)"));
    g_signal_connect(a->search_entry, "changed", G_CALLBACK(on_search), a);
    gtk_box_pack_start(GTK_BOX(obox), a->search_entry, FALSE, FALSE, 2);
    a->objects = gtk_tree_store_new(OBJ_N, G_TYPE_STRING, G_TYPE_INT);
    a->objects_view = tree(a->objects, OBJ_TEXT);
    gtk_tree_view_set_level_indentation(GTK_TREE_VIEW(a->objects_view), 4);
    g_signal_connect(gtk_tree_view_get_selection(GTK_TREE_VIEW(a->objects_view)), "changed", G_CALLBACK(on_object_pick), a);
    gtk_box_pack_start(GTK_BOX(obox), scrolled(a->objects_view), TRUE, TRUE, 0);
    gtk_notebook_append_page(GTK_NOTEBOOK(a->left_nb), obox, gtk_label_new(_("Objetos")));
}

static void build_center(App *a)
{
    a->center_nb = gtk_notebook_new();
    gtk_widget_set_can_focus(a->center_nb, TRUE);
    for (int i = 0; i < VIEW_N; i++) {
        a->areas[i] = gtk_drawing_area_new();
        g_object_set_data(G_OBJECT(a->areas[i]), "view", GINT_TO_POINTER(i));
        g_signal_connect(a->areas[i], "expose-event", G_CALLBACK(on_expose), a);
        gtk_notebook_append_page(GTK_NOTEBOOK(a->center_nb), a->areas[i], gtk_label_new(_(VIEW_NAMES[i])));
    }
    g_signal_connect(a->center_nb, "switch-page", G_CALLBACK(on_page), a);
}

static void build_right(App *a)
{
    GtkWidget *rv = gtk_vbox_new(FALSE, 6);
    gtk_container_set_border_width(GTK_CONTAINER(rv), 4);
    a->right_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(a->right_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_add_with_viewport(GTK_SCROLLED_WINDOW(a->right_scroll), rv);
    gtk_widget_set_size_request(a->right_scroll, 286, -1);   /* 268 de contenido + la barra de desplazamiento */
    GCallback ch = G_CALLBACK(on_run_changed);

    a->obj_label = small_label("");
    gtk_box_pack_start(GTK_BOX(rv), frame_box(_("Objeto"), a->obj_label), FALSE, FALSE, 0);

    GtkWidget *cb = gtk_hbox_new(FALSE, 6);
    a->clones_check = gtk_check_button_new_with_label(_("Clones"));
    gtk_widget_set_tooltip_text(a->clones_check, _("Órbitas sacadas de la covarianza del JPL, con semilla fija"));
    a->clones_spin = gtk_spin_button_new_with_range(1, MC_CLONES_MAX, 1);
    gtk_entry_set_width_chars(GTK_ENTRY(a->clones_spin), 4);
    g_signal_connect(a->clones_check, "toggled", ch, a);
    g_signal_connect(a->clones_spin, "value-changed", ch, a);
    gtk_box_pack_start(GTK_BOX(cb), a->clones_check, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(cb), a->clones_spin, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(rv), frame_box(_("Clones"), cb), FALSE, FALSE, 0);

    GtkWidget *pt = gtk_table_new(5, 2, TRUE);
    for (int i = 0; i < MC_NPLANETS; i++) {
        a->pert[i] = gtk_check_button_new_with_label(_(MC_BODIES[MC_PLANET_IDS[i]].name));
        gtk_widget_set_can_focus(a->pert[i], FALSE);
        g_signal_connect(a->pert[i], "toggled", ch, a);
        gtk_table_attach_defaults(GTK_TABLE(pt), a->pert[i], i / 4, i / 4 + 1, i % 4, i % 4 + 1);
    }
    a->moon_check = gtk_check_button_new_with_label(_("Tierra y Luna por separado"));
    gtk_widget_set_tooltip_text(a->moon_check, _("Si no, el baricentro Tierra–Luna (más rápido; alcanza lejos de la Tierra)"));
    gtk_widget_set_can_focus(a->moon_check, FALSE);
    g_signal_connect(a->moon_check, "toggled", ch, a);
    gtk_table_attach_defaults(GTK_TABLE(pt), a->moon_check, 0, 2, 4, 5);
    gtk_box_pack_start(GTK_BOX(rv), frame_box(_("Perturbadores"), pt), FALSE, FALSE, 0);

    GtkWidget *ib = gtk_vbox_new(FALSE, 3);
    GtkWidget *yh = gtk_hbox_new(FALSE, 6);
    a->years_spin = gtk_spin_button_new_with_range(1, 1000000, 10);
    gtk_entry_set_width_chars(GTK_ENTRY(a->years_spin), 8);
    g_signal_connect(a->years_spin, "value-changed", ch, a);
    gtk_box_pack_start(GTK_BOX(yh), a->years_spin, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(yh), gtk_label_new(_("años")), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ib), yh, FALSE, FALSE, 0);
    GtkWidget *dh = gtk_hbox_new(FALSE, 6);
    a->fwd_radio = gtk_radio_button_new_with_label(NULL, _("hacia adelante"));
    a->back_radio = gtk_radio_button_new_with_label_from_widget(GTK_RADIO_BUTTON(a->fwd_radio), _("hacia atrás"));
    gtk_widget_set_can_focus(a->fwd_radio, FALSE);
    gtk_widget_set_can_focus(a->back_radio, FALSE);
    g_signal_connect(a->back_radio, "toggled", ch, a);
    gtk_box_pack_start(GTK_BOX(dh), a->fwd_radio, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(dh), a->back_radio, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ib), dh, FALSE, FALSE, 0);
    a->integ_combo = gtk_combo_box_new_text();
    gtk_combo_box_append_text(GTK_COMBO_BOX(a->integ_combo), _("IAS15 (adaptativo, orden 15)"));
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->integ_combo), 0);
    gtk_widget_set_tooltip_text(a->integ_combo, _("El simbléctico híbrido (Wisdom–Holman con encuentros) para "
                                                  "10⁵–10⁶ años llega en la 0.4"));
    gtk_widget_set_can_focus(a->integ_combo, FALSE);
    gtk_box_pack_start(GTK_BOX(ib), a->integ_combo, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(rv), frame_box(_("Intervalo e integrador"), ib), FALSE, FALSE, 0);

    a->ng_check = gtk_check_button_new_with_label(_("No gravitacionales (A1, A2, A3)"));
    gtk_widget_set_tooltip_text(a->ng_check, _("Marsden–Sekanina–Yeomans, con los parámetros del JPL: llega en la 0.3"));
    gtk_widget_set_sensitive(a->ng_check, FALSE);
    gtk_box_pack_start(GTK_BOX(rv), frame_box(_("Fuerzas"), a->ng_check), FALSE, FALSE, 0);

    GtkWidget *th = gtk_vbox_new(FALSE, 3);
    GtkWidget *hh = gtk_hbox_new(FALSE, 6);
    gtk_box_pack_start(GTK_BOX(hh), gtk_label_new(_("Hilos:")), FALSE, FALSE, 0);
    a->threads_spin = gtk_spin_button_new_with_range(1, g_get_num_processors(), 1);
    gtk_widget_set_tooltip_text(a->threads_spin, _("El resultado no depende de cuántos hilos se usen"));
    g_signal_connect(a->threads_spin, "value-changed", ch, a);
    gtk_box_pack_start(GTK_BOX(hh), a->threads_spin, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(th), hh, FALSE, FALSE, 0);
    a->estimate_label = small_label(_("<small>La estimación de tiempo y tamaño, medida en esta máquina, llega en la 0.3.</small>"));
    gtk_box_pack_start(GTK_BOX(th), a->estimate_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(rv), frame_box(_("Máquina"), th), FALSE, FALSE, 0);

    a->run_button = gtk_button_new();
    gtk_activatable_set_related_action(GTK_ACTIVATABLE(a->run_button), gtk_action_group_get_action(a->actions, "Run"));
    gtk_widget_set_can_focus(a->run_button, FALSE);
    gtk_box_pack_start(GTK_BOX(rv), a->run_button, FALSE, FALSE, 4);
}

static void build_bottom(App *a)
{
    GtkWidget *bot = gtk_hbox_new(FALSE, 6);
    gtk_container_set_border_width(GTK_CONTAINER(bot), 3);
    a->progress = gtk_progress_bar_new();
    gtk_widget_set_size_request(a->progress, 200, -1);
    gtk_box_pack_start(GTK_BOX(bot), a->progress, FALSE, FALSE, 4);
    a->progress_label = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(a->progress_label),
                         _("Sin corrida en curso · año alcanzado, tiempo restante, encuentros, choques y eyecciones "
                           "aparecen acá mientras integra"));
    gtk_misc_set_alignment(GTK_MISC(a->progress_label), 0, 0.5);
    gtk_label_set_ellipsize(GTK_LABEL(a->progress_label), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(bot), a->progress_label, TRUE, TRUE, 4);
    a->pause_button = gtk_button_new();
    gtk_activatable_set_related_action(GTK_ACTIVATABLE(a->pause_button), gtk_action_group_get_action(a->actions, "Pause"));
    a->stop_button = gtk_button_new();
    gtk_activatable_set_related_action(GTK_ACTIVATABLE(a->stop_button), gtk_action_group_get_action(a->actions, "Stop"));
    gtk_widget_set_can_focus(a->pause_button, FALSE);
    gtk_widget_set_can_focus(a->stop_button, FALSE);
    gtk_box_pack_end(GTK_BOX(bot), a->stop_button, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(bot), a->pause_button, FALSE, FALSE, 0);
    a->bottom = gtk_frame_new(NULL);
    gtk_container_add(GTK_CONTAINER(a->bottom), bot);
}

static void build(App *a)
{
    a->win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(a->win), "Mechanica");
    gtk_window_set_default_size(GTK_WINDOW(a->win), 1240, 800);
    g_signal_connect(a->win, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    g_signal_connect(a->win, "key-press-event", G_CALLBACK(on_key), a);

    mc_icons_init();
    a->actions = gtk_action_group_new("main");
    gtk_action_group_set_translation_domain(a->actions, GETTEXT_PACKAGE);
    gtk_action_group_add_actions(a->actions, ACTIONS, G_N_ELEMENTS(ACTIONS), a);
    gtk_action_group_add_toggle_actions(a->actions, TOGGLE_ACTIONS, G_N_ELEMENTS(TOGGLE_ACTIONS), a);
    gtk_action_group_add_radio_actions(a->actions, VIEW_ACTIONS, G_N_ELEMENTS(VIEW_ACTIONS), VIEW_SUMMARY,
                                       G_CALLBACK(act_view), a);
    a->ui = gtk_ui_manager_new();
    gtk_ui_manager_insert_action_group(a->ui, a->actions, 0);
    gtk_ui_manager_add_ui_from_string(a->ui, UI, -1, NULL);
    gtk_window_add_accel_group(GTK_WINDOW(a->win), gtk_ui_manager_get_accel_group(a->ui));
    /* Etiquetas cortas para la barra (en visión nocturna muestra solo texto). */
    static const char *SHORT[][2] = { { "New", N_("Nueva") }, { "Run", N_("Integrar") }, { "Pause", N_("Pausa") },
                                      { "Stop", N_("Detener") }, { "ViewSummary", N_("Resumen") },
                                      { "ViewPlots", N_("Gráficas") }, { "ViewOrbits", N_("Órbitas") },
                                      { "ViewResonances", N_("Resonancias") }, { "ViewEncounters", N_("Encuentros") },
                                      { "Night", N_("Noche") } };
    for (size_t i = 0; i < G_N_ELEMENTS(SHORT); i++)
        gtk_action_set_short_label(gtk_action_group_get_action(a->actions, SHORT[i][0]), _(SHORT[i][1]));
    /* Lo que todavía no hace: integrar llega con el motor. */
    const char *later[] = { "Run", "Pause", "Stop" };
    for (int i = 0; i < 3; i++) gtk_action_set_sensitive(gtk_action_group_get_action(a->actions, later[i]), FALSE);
    gtk_toggle_action_set_active(GTK_TOGGLE_ACTION(gtk_action_group_get_action(a->actions, "Night")), a->st.night);

    GtkWidget *vbox = gtk_vbox_new(FALSE, 0);
    gtk_container_add(GTK_CONTAINER(a->win), vbox);
    a->menubar = gtk_ui_manager_get_widget(a->ui, "/Menu");
    a->toolbar = gtk_ui_manager_get_widget(a->ui, "/Tools");
    sculptor_toolbar_apply(a->toolbar, a->st.night);   /* 20 px, solo íconos: criterio de la familia */
    gtk_box_pack_start(GTK_BOX(vbox), a->menubar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(vbox), a->toolbar, FALSE, FALSE, 0);

    a->paned_l = gtk_hpaned_new();
    gtk_box_pack_start(GTK_BOX(vbox), a->paned_l, TRUE, TRUE, 0);
    build_left(a);
    gtk_paned_pack1(GTK_PANED(a->paned_l), a->left_nb, FALSE, FALSE);
    a->paned_r = gtk_hpaned_new();
    gtk_paned_pack2(GTK_PANED(a->paned_l), a->paned_r, TRUE, FALSE);
    build_center(a);
    gtk_paned_pack1(GTK_PANED(a->paned_r), a->center_nb, TRUE, FALSE);
    build_right(a);
    gtk_paned_pack2(GTK_PANED(a->paned_r), a->right_scroll, FALSE, FALSE);
    build_bottom(a);
    gtk_box_pack_start(GTK_BOX(vbox), a->bottom, FALSE, FALSE, 0);
    a->statusbar = gtk_statusbar_new();
    gtk_box_pack_start(GTK_BOX(vbox), a->statusbar, FALSE, FALSE, 0);
    gtk_paned_set_position(GTK_PANED(a->paned_l), 220);
}

/* ---------- main ---------- */

int main(int argc, char **argv)
{
    i18n_init(LOCALEDIR);
    for (int i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--data")) mc_set_data_dir(argv[i + 1]);
    if (mc_cli_wants(argc, argv)) return mc_cli_run(argc, argv);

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
    const SplashText st = { "Mechanica", "Orbits, integrated over the ages",
        N_("Integración numérica de 2, 3 y N cuerpos: asteroides, cometas y planetas, con clones, encuentros cercanos "
           "y resonancias."), MC_VERSION };
    if (a->st.splash) splash_show(splash_png, sizeof splash_png, &st);
    splash_step(0.3, _("Leyendo las corridas…"));
    splash_step(0.6, _("Armando la ventana…"));
    build(a);
    fill_objects(a);
    fill_runs(a);
    fill_run_panel(a);
    splash_close();
    gtk_widget_show_all(a->win);
    gtk_widget_grab_focus(a->center_nb);
    status(a, _("Mechanica %s — F1 muestra las teclas · el motor (IAS15, planetas, clones) se está portando de Orbit Lab"),
           MC_VERSION);
    for (int i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--view")) set_view(a, atoi(argv[i + 1]) - 1);
        else if (!strcmp(argv[i], "--example")) {
            for (int k = 0; k < MC_NPRESETS; k++)
                if (!strcmp(MC_PRESETS[k].query, argv[i + 1])) {
                    gtk_notebook_set_current_page(GTK_NOTEBOOK(a->left_nb), 1);
                    use_preset(a, k);
                }
        }
    gtk_main();
    store_run_settings(a);
    settings_save(&a->st);
    return 0;
}
