/* Mechanica — la corrida nueva (panel derecho), lanzarla en un proceso aparte y seguir su avance (abajo), y la lista
 * de corridas (pestaña «Corridas»).
 *
 * La integración corre en otro proceso, «mechanica --run carpeta/run.json», con prioridad baja: la ventana sigue
 * respondiendo y se puede cerrar sin cortar una corrida larga. El avance se lee del archivo «status» de la carpeta.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "app.h"
#include "draw.h"
#include "i18n.h"
#include "../core/presets.h"
#include "../core/run.h"

#include <errno.h>
#include <gdk/gdkkeysyms.h>
#include <glib/gstdio.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "../core/sas_compat.h"
#ifdef _WIN32
#include <windows.h>               /* GetProcessId */
#endif

enum { OBJ_COL_TEXT, OBJ_COL_N };
enum { RUN_TEXT, RUN_DIR, RUN_N };

/* Además de los elementos: posición y velocidad, extremos, T_J (bits MC_OUT_CARTESIAN, _EXTREMES, _TISSERAND). */
static const char *FIELD_LABELS[3] = { N_("x y z, vx vy vz"), N_("q mín. y e máx."), N_("Tisserand T_J") };
static const unsigned FIELD_BITS[3] = { MC_OUT_CARTESIAN, MC_OUT_EXTREMES, MC_OUT_TISSERAND };

/* ------------------------------------------------------------------ la configuración desde el panel */

static void config_from_panel(App *a, McRunConfig *c)
{
    Settings *s = &a->st;
    mc_run_config_default(c);
    c->problem = s->problem == 0 ? MC_PROBLEM_TWO : s->problem == 1 ? MC_PROBLEM_THREE : MC_PROBLEM_N;
    c->planet3 = (McBodyId)s->planet3;
    c->circular3 = s->circular3;
    c->perturbers.planets = s->perturbers;
    c->perturbers.moon = s->moon_apart;
    c->gr = c->problem == MC_PROBLEM_N;
    c->want_horizons = s->horizons && c->problem == MC_PROBLEM_N;
    c->years = s->years * (s->backward ? -1 : 1);
    const char *st = a->start_entry ? gtk_entry_get_text(GTK_ENTRY(a->start_entry)) : "";
    char *end;
    double jd = strtod(st, &end);
    c->start = st[0] && end != st && jd > 0 ? jd : NAN;
    c->out.interval_days = s->every_days > 0 ? s->every_days : NAN;
    c->step_days = s->step_days > 0 ? s->step_days : NAN;
    c->out.fields = s->fields;
    c->out.format = (McFormat)s->format;
    c->out.energy = s->energy;
    c->out.planets = 1;                  /* planets.csv: lo usan Órbitas, Rotante y Resonancias */
    c->rules.hill_factor = s->hill_factor;
    c->rules.r_max = s->r_max;
    c->threads = s->threads;
    const char *title = a->title_entry ? gtk_entry_get_text(GTK_ENTRY(a->title_entry)) : "";
    snprintf(c->title, sizeof c->title, "%s", title);
    int n = a->sbdb ? (int)a->sbdb->len : 0;
    int two = c->problem == MC_PROBLEM_TWO;
    c->objects = calloc((size_t)(n ? n : 1), sizeof(McObjectSpec));
    for (int k = 0; k < n; k++) {
        const McSbdbObject *o = &g_array_index(a->sbdb, McSbdbObject, k);
        McObjectSpec *sp = &c->objects[k];
        snprintf(sp->name, sizeof sp->name, "%s", o->name);
        snprintf(sp->des, sizeof sp->des, "%s", o->des);
        sp->comet = o->comet;
        sp->orbit = o->orbit;
        /* 2 cuerpos: solo el Sol y la órbita; ni clones ni fuerzas no gravitacionales */
        sp->clones = !two && s->clones_on && o->orbit.ncov >= 6 ? s->nclones : 0;
        sp->clone_mode = MC_CLONES_RANDOM;   /* la normal multivariada de la covarianza: la elipse de incertidumbre */
        sp->use_ng = !two && s->use_ng;
        sp->ng_years = a->preset >= 0 && !strcmp(MC_PRESETS[a->preset].query, o->des) ? MC_PRESETS[a->preset].ng_years : NAN;
    }
    c->nobjects = n;
}

static void human_size(double b, char *out, size_t n)
{
    if (b >= 1e9) snprintf(out, n, "%.2f GB", b / 1e9);
    else if (b >= 1e6) snprintf(out, n, "%.1f MB", b / 1e6);
    else snprintf(out, n, "%.0f kB", b / 1e3);
}

/* Un intervalo en días como se lee mejor. */
static void human_days(double d, char *out, size_t n)
{
    if (d >= 2 * MC_YEAR_D) snprintf(out, n, _("%.4g años"), d / MC_YEAR_D);
    else snprintf(out, n, _("%.4g días"), d);
}

/* El paso máximo y el intervalo propuesto para lo que hay en el panel; los controles se precargan con ellos y solo
 * dejan ir hacia abajo (el paso) o no más seguido que el paso (el guardado). Y el espacio en disco. */
static void update_estimate(App *a)
{
    McRunConfig c;
    config_from_panel(a, &c);
    int none = !c.nobjects;
    if (none) {
        McObjectSpec one = { 0 };
        one.orbit.q = 1; one.orbit.e = 0.5; one.orbit.epoch = MC_J2000;
        c.objects[0] = one;
        c.nobjects = 1;
    }
    int who;
    double rec = mc_run_recommended_step(&c, &who);
    if (a->st.step_days >= rec * (1 - 1e-9)) a->st.step_days = 0;
    c.step_days = a->st.step_days > 0 ? a->st.step_days : NAN;
    double step = mc_run_step(&c);
    McRunConfig d = c;
    d.out.interval_days = NAN;
    double def = mc_run_interval(&d);
    if (a->st.every_days > 0 && a->st.every_days < step) a->st.every_days = step;
    c.out.interval_days = a->st.every_days > 0 ? a->st.every_days : NAN;
    a->rec_step = rec;
    a->def_every = def;
    a->filling = 1;
    gtk_spin_button_set_range(GTK_SPIN_BUTTON(a->step_spin), rec * 1e-4, rec);
    gtk_spin_button_set_increments(GTK_SPIN_BUTTON(a->step_spin), dr_nice(rec, 10), dr_nice(rec, 2));
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(a->step_spin), step < 0.1 ? 5 : step < 10 ? 3 : 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->step_spin), step);
    double span = fabs(mc_run_span_days(&c));
    gtk_spin_button_set_range(GTK_SPIN_BUTTON(a->every_spin), step, fmax(step, span));
    gtk_spin_button_set_increments(GTK_SPIN_BUTTON(a->every_spin), dr_nice(def, 5), dr_nice(def * 10, 2));
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(a->every_spin), def < 0.1 ? 5 : def < 10 ? 3 : 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->every_spin), a->st.every_days > 0 ? a->st.every_days : def);
    gtk_widget_set_sensitive(a->step_max, a->st.step_days > 0);
    gtk_widget_set_sensitive(a->every_auto, a->st.every_days > 0);
    a->filling = 0;
    /* 2 cuerpos: un período, no un tiempo dado */
    if (c.problem == MC_PROBLEM_TWO) {
        char p[48];
        human_days(span, p, sizeof p);
        char *m = none ? g_strdup(_("<small>Un período orbital del objeto (el más largo si hay varios).</small>"))
                       : g_markup_printf_escaped(_("<small>Un período orbital: <b>%s</b> (el más largo de los objetos; en una "
                                                   "hipérbola, de 30 ua a 30 ua). La animación lo repite.</small>"), p);
        gtk_label_set_markup(GTK_LABEL(a->years_label), m);
        g_free(m);
        gtk_widget_show(a->years_label);
    } else gtk_widget_hide(a->years_label);
    char sz[32];
    human_size(mc_run_estimate_bytes(&c), sz, sizeof sz);
    int ns = mc_run_samples(&c), np = mc_run_particles(&c);
    char ev[48];
    human_days(mc_run_interval(&c), ev, sizeof ev);
    char *m = g_markup_printf_escaped(ngettext("<small>%d partícula × %d muestras (cada %s) × %d columnas\n≈ <b>%s</b> en disco</small>",
                                               "<small>%d partículas × %d muestras (cada %s) × %d columnas\n≈ <b>%s</b> en disco</small>",
                                               (unsigned long)np),
                                      np, ns, ev, mc_run_columns(c.out.fields), sz);
    gtk_label_set_markup(GTK_LABEL(a->size_label), m);
    g_free(m);
    mc_run_config_free(&c);
}

static void update_sensitivity(App *a)
{
    Settings *s = &a->st;
    int two = s->problem == 0, three = s->problem == 1, nb = s->problem == 2;
    gtk_widget_set_sensitive(a->clones_check, !two);
    gtk_widget_set_sensitive(a->clones_spin, !two && s->clones_on);
    gtk_widget_set_sensitive(a->ng_check, !two);
    gtk_widget_set_visible(a->pert2_label, two);
    gtk_widget_set_visible(a->pert3_box, three);
    gtk_widget_set_visible(a->pertn_box, nb);
    gtk_widget_set_sensitive(a->years_spin, !two);
    gtk_widget_set_sensitive(a->fwd_radio, !two);
    gtk_widget_set_sensitive(a->back_radio, !two);
    gtk_widget_set_sensitive(a->del_button, a->sbdb->len > 0);
    gtk_widget_set_sensitive(a->add_button, !a->fetching);
    int running = a->child != 0;
    gtk_action_set_sensitive(gtk_action_group_get_action(a->actions, "Run"), a->sbdb->len > 0 && !running && !a->fetching);
    gtk_action_set_sensitive(gtk_action_group_get_action(a->actions, "Pause"), running);
    gtk_action_set_sensitive(gtk_action_group_get_action(a->actions, "Stop"), running);
}

/* Las preferencias desde los controles (menos el paso y el intervalo, que tienen sus propias señales). */
void rp_store(App *a)
{
    Settings *s = &a->st;
    for (int k = 0; k < 3; k++) if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->prob_radio[k]))) s->problem = k;
    for (int i = 0; i < MC_NPLANETS; i++)
        if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->p3_radio[i]))) s->planet3 = MC_PLANET_IDS[i];
    s->circular3 = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->circ_check));
    s->clones_on = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->clones_check));
    s->nclones = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(a->clones_spin));
    s->years = gtk_spin_button_get_value(GTK_SPIN_BUTTON(a->years_spin));
    s->backward = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->back_radio));
    s->perturbers = 0;
    for (int i = 0; i < MC_NPLANETS; i++)
        if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->pert[i]))) s->perturbers |= 1u << MC_PLANET_IDS[i];
    s->moon_apart = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->moon_check));
    s->horizons = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->horizons_check));
    s->use_ng = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->ng_check));
    int n = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(a->threads_spin));
    s->threads = n == (int)g_get_num_processors() ? 0 : n;
    int el = gtk_combo_box_get_active(GTK_COMBO_BOX(a->elem_combo));
    s->fields = el == 0 ? MC_OUT_ASTEROIDAL : el == 1 ? MC_OUT_COMETARY : el == 2 ? MC_OUT_ELEMENTS : 0;
    for (int k = 0; k < 3; k++) if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->f_check[k]))) s->fields |= FIELD_BITS[k];
    s->format = gtk_combo_box_get_active(GTK_COMBO_BOX(a->format_combo));
    s->energy = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(a->energy_check));
    s->hill_factor = gtk_spin_button_get_value(GTK_SPIN_BUTTON(a->hill_spin));
    s->r_max = gtk_spin_button_get_value(GTK_SPIN_BUTTON(a->rmax_spin));
}

static void refresh(App *a)
{
    update_sensitivity(a);
    update_estimate(a);
    app_redraw(a);
}

static void on_changed(GtkWidget *w, App *a)
{
    (void)w;
    if (a->filling) return;
    rp_store(a);
    refresh(a);
}

/* El paso: el máximo (0) o uno más chico elegido. */
static void on_step(GtkSpinButton *sp, App *a)
{
    if (a->filling) return;
    double v = gtk_spin_button_get_value(sp);
    a->st.step_days = v < a->rec_step * (1 - 1e-6) ? v : 0;
    refresh(a);
}

static void on_step_max(GtkButton *b, App *a) { (void)b; a->st.step_days = 0; refresh(a); }

/* El guardado: el propuesto (0) o uno elegido, nunca más seguido que el paso. */
static void on_every(GtkSpinButton *sp, App *a)
{
    if (a->filling) return;
    double v = gtk_spin_button_get_value(sp);
    a->st.every_days = fabs(v - a->def_every) > 1e-6 * a->def_every ? v : 0;
    refresh(a);
}

static void on_every_auto(GtkButton *b, App *a) { (void)b; a->st.every_days = 0; refresh(a); }

static void fill_objects_list(App *a)
{
    gtk_list_store_clear(a->objs);
    GtkTreeIter it;
    for (guint k = 0; k < a->sbdb->len; k++) {
        const McSbdbObject *o = &g_array_index(a->sbdb, McSbdbObject, k);
        char *m = g_markup_printf_escaped("<b>%s</b>\n<small>%s · %s</small>", o->name,
                                          o->orbit.ncov >= 6 ? _("con elipse de incertidumbre") : _("sin elipse de incertidumbre"),
                                          o->orbit.has_ng ? _("con fuerzas no grav.") : o->orbit_class);
        gtk_list_store_append(a->objs, &it);
        gtk_list_store_set(a->objs, &it, OBJ_COL_TEXT, m, -1);
        g_free(m);
    }
    if (!a->sbdb->len) {
        gtk_list_store_append(a->objs, &it);
        gtk_list_store_set(a->objs, &it, OBJ_COL_TEXT, _("<i>Ninguno todavía.\nEscribí uno abajo o elegí uno en «Objetos».</i>"), -1);
    }
}

void rp_fill(App *a)
{
    a->filling = 1;
    Settings *s = &a->st;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->prob_radio[s->problem]), TRUE);
    for (int i = 0; i < MC_NPLANETS; i++)
        if (MC_PLANET_IDS[i] == s->planet3) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->p3_radio[i]), TRUE);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->circ_check), s->circular3);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->clones_check), s->clones_on);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->clones_spin), s->nclones);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->years_spin), s->years);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(s->backward ? a->back_radio : a->fwd_radio), TRUE);
    for (int i = 0; i < MC_NPLANETS; i++)
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->pert[i]), (s->perturbers >> MC_PLANET_IDS[i]) & 1);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->moon_check), s->moon_apart);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->horizons_check), s->horizons);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->ng_check), s->use_ng);
    int ncpu = (int)g_get_num_processors();
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->threads_spin), s->threads > 0 && s->threads < ncpu ? s->threads : ncpu);
    int ast = s->fields & MC_OUT_ASTEROIDAL, com = s->fields & MC_OUT_COMETARY;
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->elem_combo), ast && com ? 2 : com ? 1 : ast ? 0 : 3);
    for (int k = 0; k < 3; k++) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->f_check[k]), (s->fields & FIELD_BITS[k]) != 0);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->format_combo), s->format);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->energy_check), s->energy);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->hill_spin), s->hill_factor);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(a->rmax_spin), s->r_max);
    a->filling = 0;
    fill_objects_list(a);
    update_sensitivity(a);
    update_estimate(a);
}

/* ------------------------------------------------------------------ bajar del JPL (en otro hilo) */

typedef struct {
    App *a;
    char query[128];
    int rc;
    McSbdbObject obj;
    char err[2048];
} Fetch;

void rp_add_object(App *a, const McSbdbObject *o)
{
    for (guint k = 0; k < a->sbdb->len; k++) {
        McSbdbObject *e = &g_array_index(a->sbdb, McSbdbObject, k);
        /* el mismo objeto: queda el que trae más (la covarianza del JPL antes que el catálogo) */
        if (!strcmp(e->des, o->des)) {
            if (o->orbit.ncov >= e->orbit.ncov) *e = *o;
            fill_objects_list(a);
            refresh(a);
            return;
        }
    }
    g_array_append_val(a->sbdb, *o);
    fill_objects_list(a);
    refresh(a);
}

static gboolean fetch_done(gpointer data)
{
    Fetch *f = data;
    App *a = f->a;
    a->fetching = 0;
    if (f->rc == 0) {
        rp_add_object(a, &f->obj);
        app_status(a, _("%s: órbita del JPL, época JD %.1f%s"), f->obj.name, f->obj.orbit.epoch,
                   f->obj.orbit.ncov >= 6 ? _(", con elipse de incertidumbre") : _(", sin elipse de incertidumbre: sin clones"));
        gtk_entry_set_text(GTK_ENTRY(a->obj_entry), "");
    } else if (f->rc == -2) {
        mc_message(a, GTK_MESSAGE_INFO, _("«%s» coincide con varios objetos. Escribí uno de estos:\n\n%s"), f->query, f->err);
        app_status(a, _("«%s»: varios objetos"), f->query);
    } else {
        mc_message(a, GTK_MESSAGE_WARNING, _("No se pudo bajar «%s» del JPL:\n%s"), f->query, f->err);
        app_status(a, _("«%s»: no se pudo bajar"), f->query);
    }
    fill_objects_list(a);
    refresh(a);
    g_free(f);
    return FALSE;
}

static gpointer fetch_thread(gpointer data)
{
    Fetch *f = data;
    char url[1024];
    mc_sbdb_url(f->query, url, sizeof url);
    char *txt = mc_fetch(url, f->err, sizeof f->err);
    f->rc = txt ? mc_sbdb_parse(txt, &f->obj, f->err, sizeof f->err) : -1;
    free(txt);
    g_idle_add(fetch_done, f);
    return NULL;
}

void rp_fetch(App *a, const char *query)
{
    while (*query == ' ') query++;
    if (!query[0] || a->fetching) return;
    Fetch *f = g_new0(Fetch, 1);
    f->a = a;
    snprintf(f->query, sizeof f->query, "%s", query);
    a->fetching = 1;
    update_sensitivity(a);
    app_status(a, _("Bajando «%s» del Small-Body Database del JPL…"), f->query);
    g_thread_unref(g_thread_new("sbdb", fetch_thread, f));
}

static void on_add(GtkWidget *w, App *a) { (void)w; rp_fetch(a, gtk_entry_get_text(GTK_ENTRY(a->obj_entry))); }

static void on_del(GtkWidget *w, App *a)
{
    (void)w;
    GtkTreeModel *m;
    GtkTreeIter it;
    if (!gtk_tree_selection_get_selected(gtk_tree_view_get_selection(GTK_TREE_VIEW(a->objs_view)), &m, &it)) {
        if (a->sbdb->len) g_array_remove_index(a->sbdb, a->sbdb->len - 1);
    } else {
        GtkTreePath *p = gtk_tree_model_get_path(m, &it);
        int k = gtk_tree_path_get_indices(p)[0];
        gtk_tree_path_free(p);
        if (k < (int)a->sbdb->len) g_array_remove_index(a->sbdb, (guint)k);
    }
    fill_objects_list(a);
    refresh(a);
}

void rp_use_preset(App *a, int k)
{
    a->preset = k;
    if (k < 0) return;
    const McPreset *p = &MC_PRESETS[k];
    Settings *s = &a->st;
    s->problem = 2;
    s->years = p->years;
    s->backward = 0;
    s->clones_on = p->clones > 0;
    if (p->clones > 0) s->nclones = p->clones;
    s->perturbers = p->planets;
    s->moon_apart = p->moon;
    s->step_days = 0;
    s->every_days = 0;
    g_array_set_size(a->sbdb, 0);
    gtk_entry_set_text(GTK_ENTRY(a->start_entry), "");
    gtk_entry_set_text(GTK_ENTRY(a->title_entry), "");
    rp_fill(a);
    rp_fetch(a, p->query);
    app_redraw(a);
}

/* ------------------------------------------------------------------ lanzar y seguir */

static void read_status(const char *dir, GHashTable *kv)
{
    char *p = g_build_filename(dir, "status", NULL), *txt = NULL;
    if (g_file_get_contents(p, &txt, NULL, NULL)) {
        char **lines = g_strsplit(txt, "\n", -1);
        for (int k = 0; lines[k]; k++) {
            char *eq = strchr(lines[k], '=');
            if (eq) { *eq = 0; g_hash_table_insert(kv, g_strdup(lines[k]), g_strdup(eq + 1)); }
        }
        g_strfreev(lines);
    }
    g_free(txt);
    g_free(p);
}

static double kv_num(GHashTable *kv, const char *k, double def)
{
    const char *v = g_hash_table_lookup(kv, k);
    return v ? g_ascii_strtod(v, NULL) : def;
}

static void human_time(double s, char *out, size_t n)
{
    if (s < 0) snprintf(out, n, "?");
    else if (s < 90) snprintf(out, n, "%.0f s", s);
    else if (s < 5400) snprintf(out, n, "%.0f min", s / 60);
    else snprintf(out, n, "%.1f h", s / 3600);
}

static gboolean on_tick(gpointer data)
{
    App *a = data;
    if (!a->child) return FALSE;
    GHashTable *kv = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    read_status(a->run_dir, kv);
    double f = kv_num(kv, "fraction", 0), jd = kv_num(kv, "jd", MC_J2000), eta = kv_num(kv, "eta_s", -1);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(a->progress), f < 0 ? 0 : f > 1 ? 1 : f);
    char pct[16], left[32];
    snprintf(pct, sizeof pct, "%.1f %%", 100 * f);
    gtk_progress_bar_set_text(GTK_PROGRESS_BAR(a->progress), pct);
    human_time(eta, left, sizeof left);
    const char *phase = g_hash_table_lookup(kv, "phase");
    char *m;
    if (!phase || !strcmp(phase, "prepare"))
        m = g_strdup(_("Preparando: bajando los planetas y llevando las órbitas a la época común…"));
    else
        m = g_strdup_printf(_("%sAño %.1f · activas %.0f de %.0f · encuentros %.0f · choques %.0f · eyecciones %.0f · falta %s"),
                            a->child_paused ? _("En pausa · ") : "", 2000.0 + (jd - MC_J2000) / MC_YEAR_D,
                            kv_num(kv, "active", 0), kv_num(kv, "total", 0), kv_num(kv, "encounters", 0),
                            kv_num(kv, "collisions", 0) + kv_num(kv, "sun", 0), kv_num(kv, "ejections", 0), left);
    gtk_label_set_text(GTK_LABEL(a->progress_label), m);
    g_free(m);
    g_hash_table_destroy(kv);
    return TRUE;
}

static void on_child_exit(GPid pid, gint status, gpointer data)
{
    App *a = data;
    g_spawn_close_pid(pid);
    a->child = 0;
    a->child_paused = 0;
    if (a->timer) { g_source_remove(a->timer); a->timer = 0; }
    int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    if (code == 0) {
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(a->progress), 1);
        gtk_label_set_text(GTK_LABEL(a->progress_label), _("Integración terminada"));
        app_status(a, _("Integración terminada: %s"), a->run_dir);
    } else if (code == 3) {
        gtk_label_set_text(GTK_LABEL(a->progress_label), _("Integración detenida; lo integrado quedó guardado"));
        app_status(a, _("Integración detenida: %s"), a->run_dir);
    } else {
        gtk_label_set_text(GTK_LABEL(a->progress_label), _("La integración terminó con un error (ver la terminal)"));
        app_status(a, _("La integración terminó con el error %d"), code);
    }
    update_sensitivity(a);
    rp_fill_runs(a);
    rp_select_run(a, a->run_dir);
}

#ifndef _WIN32
static void lower_priority(gpointer data) { (void)data; setpriority(PRIO_PROCESS, 0, 10); }
#else
/* Windows no tiene señales: la ventana le avisa a la integración con archivos en su carpeta («pause», «stop»),
 * que el proceso que integra mira dos veces por segundo (cli.c). */
static void flag_file(const char *dir, const char *name, int on)
{
    char *p = g_build_filename(dir, name, NULL);
    if (on) g_file_set_contents(p, "", 0, NULL);
    else g_remove(p);
    g_free(p);
}
#endif

/* El número de la próxima «Integración N»: uno más que las corridas que hay (o que el mayor N usado). */
static int next_run_number(void)
{
    char *root = g_build_filename(mc_data_dir(), "runs", NULL);
    GDir *d = g_dir_open(root, 0, NULL);
    int n = 0, top = 0;
    if (d) {
        const char *name;
        while ((name = g_dir_read_name(d))) {
            char *rj = g_build_filename(root, name, "run.json", NULL);
            JVal *j = json_load(rj);
            if (j) {
                n++;
                const char *t = json_str(json_get(j, "title"), "");
                const char *sp = strrchr(t, ' ');
                if (sp && sp[1] >= '0' && sp[1] <= '9') { int v = atoi(sp + 1); if (v > top) top = v; }
                json_free(j);
            }
            g_free(rj);
        }
        g_dir_close(d);
    }
    g_free(root);
    return (n > top ? n : top) + 1;
}

void rp_start(App *a)
{
    if (a->child || !a->sbdb->len) return;
    rp_store(a);
    settings_save(&a->st);
    McRunConfig c;
    config_from_panel(a, &c);
    if (!(c.out.fields & MC_OUT_ELEMENTS) && !(c.out.fields & MC_OUT_CARTESIAN)) c.out.fields |= MC_OUT_ASTEROIDAL;
    /* el nombre: el elegido o «Integración N» */
    if (!c.title[0]) snprintf(c.title, sizeof c.title, _("Integración %d"), next_run_number());
    /* la carpeta: fecha y hora, y el nombre */
    char stamp[32], clean[48];
    time_t now = time(NULL);
    strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", localtime(&now));
    int k = 0;
    for (const char *p = c.title; *p && k < 40; p++) clean[k++] = g_ascii_isalnum(*p) || *p == '-' ? *p : '_';
    clean[k] = 0;
    char *leaf = g_strdup_printf("%s-%s", stamp, clean);
    char *dir = g_build_filename(mc_data_dir(), "runs", leaf, NULL);
    g_free(leaf);
    g_mkdir_with_parents(dir, 0755);
    char *rj = g_build_filename(dir, "run.json", NULL);
    if (mc_run_config_write(&c, rj) < 0) {
        mc_message(a, GTK_MESSAGE_WARNING, _("No se pudo escribir %s"), rj);
        g_free(rj); g_free(dir); mc_run_config_free(&c);
        return;
    }
    mc_run_config_free(&c);
    char exe[1024];
#ifdef _WIN32
    ssize_t n = -1;                     /* Windows: «mechanica», que sas_spawn_bg busca junto al programa */
#else
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n <= 0) n = readlink("/proc/curproc/exe", exe, sizeof exe - 1);
#endif
    if (n <= 0) snprintf(exe, sizeof exe, "mechanica"); else exe[n] = 0;
    char *argv[] = { exe, "--run", rj, "--data", (char *)mc_data_dir(), NULL };
    GError *err = NULL;
    GPid pid;
#ifdef _WIN32
    /* sin ventana de consola y con prioridad baja; GPid es el HANDLE del proceso */
    void *proc = NULL;
    gboolean ok = sas_spawn_bg(argv, 1, &proc) == 0;
    pid = proc;
    if (!ok) err = g_error_new_literal(G_SPAWN_ERROR, G_SPAWN_ERROR_FAILED, exe);
#else
    gboolean ok = g_spawn_async(NULL, argv, NULL, G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_STDOUT_TO_DEV_NULL, lower_priority,
                                NULL, &pid, &err);
#endif
    if (!ok) {
        mc_message(a, GTK_MESSAGE_WARNING, _("No se pudo lanzar la integración:\n%s"), err->message);
        g_error_free(err);
    } else {
        a->child = pid;
        a->child_paused = 0;
        snprintf(a->run_dir, sizeof a->run_dir, "%s", dir);
        g_child_watch_add(pid, on_child_exit, a);
        a->timer = g_timeout_add(1000, on_tick, a);
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(a->progress), 0);
#ifdef _WIN32
        app_status(a, _("Integrando en %s (proceso %d)"), dir, (int)GetProcessId(pid));
#else
        app_status(a, _("Integrando en %s (proceso %d)"), dir, (int)pid);
#endif
        gtk_entry_set_text(GTK_ENTRY(a->title_entry), "");
        rp_fill_runs(a);
        on_tick(a);
    }
    update_sensitivity(a);
    g_free(rj);
    g_free(dir);
}

void rp_pause(App *a)
{
    if (!a->child) return;
    a->child_paused = !a->child_paused;
#ifdef _WIN32
    flag_file(a->run_dir, "pause", a->child_paused);
#else
    kill(a->child, a->child_paused ? SIGSTOP : SIGCONT);
#endif
    app_status(a, a->child_paused ? _("Integración en pausa") : _("Integración reanudada"));
    on_tick(a);
}

void rp_stop(App *a)
{
    if (!a->child) return;
#ifdef _WIN32
    if (a->child_paused) { flag_file(a->run_dir, "pause", 0); a->child_paused = 0; }
    flag_file(a->run_dir, "stop", 1);
#else
    if (a->child_paused) { kill(a->child, SIGCONT); a->child_paused = 0; }
    kill(a->child, SIGTERM);
#endif
    app_status(a, _("Deteniendo la integración…"));
}

void rp_quit(App *a)
{
    /* La corrida en curso sigue sola; si estaba en pausa, se la reanuda para que no quede detenida. */
#ifdef _WIN32
    if (a->child && a->child_paused) flag_file(a->run_dir, "pause", 0);
#else
    if (a->child && a->child_paused) kill(a->child, SIGCONT);
#endif
}

/* ------------------------------------------------------------------ la lista de corridas */

typedef struct { char *dir, *leaf, *title, *group, *line; int comet; } RunItem;

static int cmp_runs(const void *x, const void *y)
{
    const RunItem *a = x, *b = y;
    return strcmp(b->leaf, a->leaf);   /* la más nueva primero */
}

static double dir_bytes(const char *dir)
{
    double total = 0;
    GDir *d = g_dir_open(dir, 0, NULL);
    if (!d) return 0;
    const char *n;
    while ((n = g_dir_read_name(d))) {
        char *f = g_build_filename(dir, n, NULL);
        GStatBuf st;
        if (g_stat(f, &st) == 0 && S_ISREG(st.st_mode)) total += (double)st.st_size;
        g_free(f);
    }
    g_dir_close(d);
    return total;
}

/* El proceso que integra esa carpeta, si sigue vivo (0 si no). */
static pid_t running_pid(App *a, const char *dir)
{
    if (a->child && !strcmp(a->run_dir, dir)) return 1;     /* (en Windows, a->child es un HANDLE) */
    GHashTable *kv = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    read_status(dir, kv);
    char *sp = g_build_filename(dir, "summary.json", NULL);
    int done = g_file_test(sp, G_FILE_TEST_EXISTS);
    g_free(sp);
    pid_t pid = (pid_t)kv_num(kv, "pid", 0);
    g_hash_table_destroy(kv);
    return !done && pid > 0 && sas_pid_alive(pid) ? pid : 0;
}

/* Un texto corto del estado de una corrida: en curso, terminada, con choques… */
static char *run_state(App *a, const char *dir)
{
    char *sp = g_build_filename(dir, "summary.json", NULL);
    JVal *s = json_load(sp);
    g_free(sp);
    if (!s) {
        GHashTable *kv = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
        read_status(dir, kv);
        double f = kv_num(kv, "fraction", -1);
        char *r = f < 0 ? g_strdup(_("sin integrar"))
                        : running_pid(a, dir) ? g_strdup_printf(_("en curso, %.0f %%"), 100 * f)
                                              : g_strdup_printf(_("interrumpida en %.0f %%"), 100 * f);
        g_hash_table_destroy(kv);
        return r;
    }
    const JVal *ps = json_get(s, "particles");
    int col = 0, ej = 0;
    for (int k = 0; k < json_len(ps); k++) {
        const char *f = json_str(json_get(json_at(ps, k), "fate"), "active");
        col += !strcmp(f, "planet") || !strcmp(f, "sun");
        ej += !strcmp(f, "ejected");
    }
    GString *g = g_string_new(json_bool(json_get(s, "cancelled"), 0) ? _("detenida") : _("terminada"));
    if (col) g_string_append_printf(g, ngettext(" · %d choque", " · %d choques", (unsigned long)col), col);
    if (ej) g_string_append_printf(g, ngettext(" · %d eyección", " · %d eyecciones", (unsigned long)ej), ej);
    json_free(s);
    return g_string_free(g, FALSE);
}

/* La línea chica de la ficha: «N cuerpos · 1000 a · 2.1 MB · terminada». */
static char *run_line(App *a, const char *dir, const JVal *j)
{
    const char *pr = json_str(json_get(j, "problem"), "n");
    const char *kind = !strcmp(pr, "two") ? _("2 cuerpos") : !strcmp(pr, "three") ? _("3 cuerpos") : _("N cuerpos");
    char *sp = g_build_filename(dir, "summary.json", NULL);
    JVal *s = json_load(sp);
    g_free(sp);
    double days = NAN;
    if (s) days = json_num(json_get(s, "jd_end"), 0) - json_num(json_get(s, "jd_start"), 0);
    else {
        char *rp = g_build_filename(dir, "run.json", NULL), err[256];
        McRunConfig c;
        if (mc_run_config_read(&c, rp, err, sizeof err) == 0) { days = mc_run_span_days(&c); mc_run_config_free(&c); }
        g_free(rp);
    }
    json_free(s);
    char span[32], size[32];
    dr_span_years(days / MC_YEAR_D, span, sizeof span);
    human_size(dir_bytes(dir), size, sizeof size);
    char *state = run_state(a, dir);
    char *r = g_strdup_printf("%s · %s%s · %s · %s", kind, days < 0 ? "−" : "", span, size, state);
    g_free(state);
    return r;
}

void rp_fill_runs(App *a)
{
    gtk_tree_store_clear(a->runs);
    GtkTreeIter it, parent;
    char *root = g_build_filename(mc_data_dir(), "runs", NULL);
    GDir *d = g_dir_open(root, 0, NULL);
    GArray *items = g_array_new(FALSE, TRUE, sizeof(RunItem));
    if (d) {
        const char *name;
        while ((name = g_dir_read_name(d))) {
            char *full = g_build_filename(root, name, NULL), *rj = g_build_filename(full, "run.json", NULL);
            JVal *j = json_load(rj);
            if (j) {
                RunItem r = { full, g_strdup(name), NULL, NULL, NULL, 0 };
                const JVal *obs = json_get(j, "objects");
                const char *first = json_str(json_get(json_at(obs, 0), "name"), "?");
                r.comet = json_bool(json_get(json_at(obs, 0), "comet"), 0);
                const char *t = json_str(json_get(j, "title"), "");
                if (t[0]) r.title = g_strdup(t);
                else {
                    /* las corridas de antes de los nombres: los objetos */
                    GString *g = g_string_new("");
                    for (int k = 0; k < json_len(obs); k++) {
                        if (k == 3) { g_string_append_printf(g, _(" y %d más"), json_len(obs) - 3); break; }
                        g_string_append_printf(g, "%s%s", k ? ", " : "", json_str(json_get(json_at(obs, k), "name"), "?"));
                    }
                    r.title = g_string_free(g, FALSE);
                }
                r.group = a->st.group_by == 1 ? g_strdup(r.comet ? _("Cometas") : _("Asteroides"))
                        : a->st.group_by == 2 ? g_strndup(name, 8) : g_strdup(first);
                r.line = run_line(a, full, j);
                g_array_append_val(items, r);
                json_free(j);
            } else g_free(full);
            g_free(rj);
        }
        g_dir_close(d);
    }
    qsort(items->data, items->len, sizeof(RunItem), cmp_runs);
    GHashTable *groups = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    GtkTreeIter sel_it;
    int have_sel = 0;
    for (guint k = 0; k < items->len; k++) {
        RunItem *r = &g_array_index(items, RunItem, k);
        GtkTreeIter *gp = g_hash_table_lookup(groups, r->group);
        if (!gp) {
            gp = g_new(GtkTreeIter, 1);
            const char *label = r->group;
            char date[32];
            if (a->st.group_by == 2 && strlen(r->group) == 8) {
                snprintf(date, sizeof date, "%.4s-%.2s-%.2s", r->group, r->group + 4, r->group + 6);
                label = date;
            }
            char *m = g_markup_printf_escaped("<b>%s</b>", label);
            gtk_tree_store_append(a->runs, gp, NULL);
            gtk_tree_store_set(a->runs, gp, RUN_TEXT, m, RUN_DIR, NULL, -1);
            g_free(m);
            g_hash_table_insert(groups, g_strdup(r->group), gp);
        }
        parent = *gp;
        char *m = g_markup_printf_escaped("%s\n<small>%s</small>", r->title, r->line);
        gtk_tree_store_append(a->runs, &it, &parent);
        gtk_tree_store_set(a->runs, &it, RUN_TEXT, m, RUN_DIR, r->dir, -1);
        if (a->sel_dir[0] && !strcmp(a->sel_dir, r->dir)) { sel_it = it; have_sel = 1; }
        g_free(m);
        g_free(r->dir); g_free(r->leaf); g_free(r->title); g_free(r->group); g_free(r->line);
    }
    if (!items->len) {
        char s[512];
        snprintf(s, sizeof s, "<i>%s</i>\n<small>%s</small>", _("Todavía no hay integraciones."),
                 _("Cada integración tendrá acá su ficha."));
        gtk_tree_store_append(a->runs, &it, NULL);
        gtk_tree_store_set(a->runs, &it, RUN_TEXT, s, RUN_DIR, NULL, -1);
    }
    g_hash_table_destroy(groups);
    g_array_free(items, TRUE);
    g_free(root);
    gtk_tree_view_expand_all(GTK_TREE_VIEW(a->runs_view));
    if (have_sel) {
        GtkTreeSelection *s = gtk_tree_view_get_selection(GTK_TREE_VIEW(a->runs_view));
        g_signal_handlers_block_matched(s, G_SIGNAL_MATCH_DATA, 0, 0, NULL, NULL, a);
        gtk_tree_selection_select_iter(s, &sel_it);
        g_signal_handlers_unblock_matched(s, G_SIGNAL_MATCH_DATA, 0, 0, NULL, NULL, a);
    }
}

void rp_select_run(App *a, const char *dir)
{
    json_free(a->sel_summary);
    json_free(a->sel_run);
    a->sel_summary = a->sel_run = NULL;
    a->sel_dir[0] = 0;
    RunData *rd = NULL;
    if (dir && dir[0]) {
        snprintf(a->sel_dir, sizeof a->sel_dir, "%s", dir);
        char *p = g_build_filename(dir, "summary.json", NULL);
        a->sel_summary = json_load(p);
        g_free(p);
        p = g_build_filename(dir, "run.json", NULL);
        a->sel_run = json_load(p);
        g_free(p);
        char err[512];
        GdkWindow *w = gtk_widget_get_window(a->win);
        GdkCursor *busy = gdk_cursor_new(GDK_WATCH);
        if (w) { gdk_window_set_cursor(w, busy); gdk_flush(); }
        rd = rd_load(dir, err, sizeof err);
        if (w) gdk_window_set_cursor(w, NULL);
        gdk_cursor_unref(busy);
    }
    views_set_run(&a->views, rd);
    app_show_pages(a);
    app_redraw(a);
}

/* Borra la carpeta de una corrida: sus archivos (no hay subcarpetas) y la carpeta. */
static int remove_run_dir(const char *dir, char *err, int len)
{
    GDir *d = g_dir_open(dir, 0, NULL);
    if (!d) { snprintf(err, (size_t)len, "%s", g_strerror(errno)); return -1; }
    const char *n;
    int rc = 0;
    while ((n = g_dir_read_name(d))) {
        char *f = g_build_filename(dir, n, NULL);
        if (g_remove(f) != 0) { snprintf(err, (size_t)len, "%s: %s", f, g_strerror(errno)); rc = -1; }
        g_free(f);
    }
    g_dir_close(d);
    if (rc == 0 && g_rmdir(dir) != 0) { snprintf(err, (size_t)len, "%s: %s", dir, g_strerror(errno)); rc = -1; }
    return rc;
}

void rp_delete_run(App *a, const char *dir)
{
    if (!dir || !dir[0]) return;
    if (running_pid(a, dir)) {
        mc_message(a, GTK_MESSAGE_INFO, "%s", _("Esta integración está integrando. Detenela antes de borrarla."));
        return;
    }
    char *rj = g_build_filename(dir, "run.json", NULL);
    JVal *j = json_load(rj);
    g_free(rj);
    char *title = g_strdup(json_str(json_get(j, "title"), ""));
    json_free(j);
    int nfiles = 0;
    GDir *d = g_dir_open(dir, 0, NULL);
    if (d) { while (g_dir_read_name(d)) nfiles++; g_dir_close(d); }
    char size[32];
    human_size(dir_bytes(dir), size, sizeof size);
    GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(a->win), GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING, GTK_BUTTONS_NONE,
                                            _("¿Borrar la integración «%s»?"), title[0] ? title : dir);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dlg),
        ngettext("Se elimina %d archivo (%s) de la carpeta\n%s\ny la carpeta. No se puede deshacer.",
                 "Se eliminan los %d archivos (%s) de la carpeta\n%s\ny la carpeta. No se puede deshacer.", (unsigned long)nfiles),
        nfiles, size, dir);
    gtk_dialog_add_button(GTK_DIALOG(dlg), GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL);
    gtk_dialog_add_button(GTK_DIALOG(dlg), _("Borrar todo"), GTK_RESPONSE_ACCEPT);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_CANCEL);
    int r = gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);
    if (r == GTK_RESPONSE_ACCEPT) {
        char err[1200];
        int was_sel = !strcmp(a->sel_dir, dir);
        if (was_sel) rp_select_run(a, NULL);
        if (remove_run_dir(dir, err, sizeof err) < 0) mc_message(a, GTK_MESSAGE_WARNING, _("No se pudo borrar todo:\n%s"), err);
        else app_status(a, _("Integración borrada: %s"), title[0] ? title : dir);
        rp_fill_runs(a);
    }
    g_free(title);
}

static void on_menu_delete(GtkMenuItem *m, App *a) { (void)m; rp_delete_run(a, a->menu_dir); }

static void on_menu_open_folder(GtkMenuItem *m, App *a)
{
    (void)m;
    char *uri = g_filename_to_uri(a->menu_dir, NULL, NULL);
    if (uri) gtk_show_uri(NULL, uri, GDK_CURRENT_TIME, NULL);
    g_free(uri);
}

/* Clic derecho en una ficha: borrarla (con confirmación) o abrir su carpeta. */
static gboolean on_runs_button(GtkWidget *w, GdkEventButton *e, App *a)
{
    if (e->type != GDK_BUTTON_PRESS || e->button != 3) return FALSE;
    GtkTreePath *path;
    if (!gtk_tree_view_get_path_at_pos(GTK_TREE_VIEW(w), (int)e->x, (int)e->y, &path, NULL, NULL, NULL)) return TRUE;
    GtkTreeIter it;
    char *dir = NULL;
    if (gtk_tree_model_get_iter(GTK_TREE_MODEL(a->runs), &it, path)) gtk_tree_model_get(GTK_TREE_MODEL(a->runs), &it, RUN_DIR, &dir, -1);
    gtk_tree_path_free(path);
    if (!dir) return TRUE;
    snprintf(a->menu_dir, sizeof a->menu_dir, "%s", dir);
    g_free(dir);
    if (!a->runs_menu) {
        a->runs_menu = gtk_menu_new();
        GtkWidget *open = gtk_menu_item_new_with_label(_("Abrir la carpeta"));
        GtkWidget *del = gtk_menu_item_new_with_label(_("Borrar la integración…"));
        g_signal_connect(open, "activate", G_CALLBACK(on_menu_open_folder), a);
        g_signal_connect(del, "activate", G_CALLBACK(on_menu_delete), a);
        gtk_menu_shell_append(GTK_MENU_SHELL(a->runs_menu), open);
        gtk_menu_shell_append(GTK_MENU_SHELL(a->runs_menu), gtk_separator_menu_item_new());
        gtk_menu_shell_append(GTK_MENU_SHELL(a->runs_menu), del);
        gtk_widget_show_all(a->runs_menu);
    }
    gtk_menu_popup(GTK_MENU(a->runs_menu), NULL, NULL, NULL, NULL, e->button, e->time);
    return TRUE;
}

static gboolean on_runs_key(GtkWidget *w, GdkEventKey *e, App *a)
{
    if (e->keyval != GDK_KEY_Delete) return FALSE;
    GtkTreeModel *m;
    GtkTreeIter it;
    char *dir = NULL;
    if (gtk_tree_selection_get_selected(gtk_tree_view_get_selection(GTK_TREE_VIEW(w)), &m, &it))
        gtk_tree_model_get(m, &it, RUN_DIR, &dir, -1);
    if (dir) rp_delete_run(a, dir);
    g_free(dir);
    return TRUE;
}

void rp_runs_connect(App *a)
{
    g_signal_connect(a->runs_view, "button-press-event", G_CALLBACK(on_runs_button), a);
    g_signal_connect(a->runs_view, "key-press-event", G_CALLBACK(on_runs_key), a);
}

/* ------------------------------------------------------------------ construcción */

static GtkWidget *check(const char *label, App *a, int focus)
{
    GtkWidget *c = gtk_check_button_new_with_label(label);
    if (!focus) gtk_widget_set_can_focus(c, FALSE);
    g_signal_connect(c, "toggled", G_CALLBACK(on_changed), a);
    return c;
}

static GtkWidget *label_left(const char *text)
{
    GtkWidget *l = gtk_label_new(text);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    return l;
}

static GtkWidget *tiny_button(const char *label, const char *tip)
{
    GtkWidget *b = gtk_button_new_with_label(label);
    gtk_widget_set_can_focus(b, FALSE);
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_HALF);
    gtk_widget_set_tooltip_text(b, tip);
    return b;
}

/* «Ahora»: la fecha juliana de este momento, en TDB como el resto (TT − UTC = 69,184 s desde 2017; TDB − TT no
 * llega a 2 ms). */
static void on_start_now(GtkButton *b, App *a)
{
    double jd = 2440587.5 + (g_get_real_time() / 1e6 + 69.184) / 86400.0;
    char t[32];
    g_ascii_formatd(t, sizeof t, "%.5f", jd);
    gtk_entry_set_text(GTK_ENTRY(a->start_entry), t);
}

void rp_build_right(App *a)
{
    a->sbdb = g_array_new(FALSE, TRUE, sizeof(McSbdbObject));
    GtkWidget *rv = gtk_vbox_new(FALSE, 6);
    gtk_container_set_border_width(GTK_CONTAINER(rv), 4);
    a->right_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(a->right_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_add_with_viewport(GTK_SCROLLED_WINDOW(a->right_scroll), rv);
    gtk_widget_set_size_request(a->right_scroll, 330, -1);
    GCallback ch = G_CALLBACK(on_changed);

    /* el nombre */
    GtkWidget *nh = gtk_hbox_new(FALSE, 6);
    gtk_box_pack_start(GTK_BOX(nh), gtk_label_new(_("Nombre:")), FALSE, FALSE, 0);
    a->title_entry = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(a->title_entry), 120);
    gtk_widget_set_tooltip_text(a->title_entry, _("El nombre de la integración en «Integraciones». Vacío: «Integración N»"));
    gtk_box_pack_start(GTK_BOX(nh), a->title_entry, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(rv), app_frame(_("Integración"), nh), FALSE, FALSE, 0);

    /* el problema */
    GtkWidget *pb = gtk_vbox_new(FALSE, 2);
    const char *PROB[3] = { N_("2 cuerpos: el Sol y el objeto"), N_("3 cuerpos: el Sol, un planeta y el objeto"),
                            N_("N cuerpos: el Sol y los perturbadores") };
    for (int k = 0; k < 3; k++) {
        a->prob_radio[k] = k ? gtk_radio_button_new_with_label_from_widget(GTK_RADIO_BUTTON(a->prob_radio[0]), _(PROB[k]))
                             : gtk_radio_button_new_with_label(NULL, _(PROB[k]));
        gtk_widget_set_can_focus(a->prob_radio[k], FALSE);
        g_signal_connect(a->prob_radio[k], "toggled", ch, a);
        gtk_box_pack_start(GTK_BOX(pb), a->prob_radio[k], FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(rv), app_frame(_("Problema"), pb), FALSE, FALSE, 0);

    /* los objetos */
    GtkWidget *ob = gtk_vbox_new(FALSE, 3);
    a->objs = gtk_list_store_new(OBJ_COL_N, G_TYPE_STRING);
    a->objs_view = gtk_tree_view_new_with_model(GTK_TREE_MODEL(a->objs));
    gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(a->objs_view), FALSE);
    GtkCellRenderer *r = gtk_cell_renderer_text_new();
    g_object_set(r, "ellipsize", PANGO_ELLIPSIZE_END, NULL);
    gtk_tree_view_append_column(GTK_TREE_VIEW(a->objs_view),
                                gtk_tree_view_column_new_with_attributes("", r, "markup", OBJ_COL_TEXT, NULL));
    GtkWidget *osc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(osc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(osc), GTK_SHADOW_IN);
    gtk_container_add(GTK_CONTAINER(osc), a->objs_view);
    gtk_widget_set_size_request(osc, -1, 96);
    gtk_box_pack_start(GTK_BOX(ob), osc, FALSE, FALSE, 0);
    GtkWidget *eh = gtk_hbox_new(FALSE, 3);
    a->obj_entry = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(a->obj_entry), 12);
    gtk_widget_set_tooltip_text(a->obj_entry, _("Número, nombre o designación: 99942, Bennu, 1P, 2024 YR4, C/2023 A3"));
    g_signal_connect(a->obj_entry, "activate", G_CALLBACK(on_add), a);
    a->add_button = gtk_button_new_with_label(_("Agregar"));
    gtk_widget_set_tooltip_text(a->add_button, _("Bajar la órbita y su covarianza del Small-Body Database del JPL"));
    a->del_button = gtk_button_new_with_label(_("Quitar el elegido"));
    gtk_widget_set_can_focus(a->add_button, FALSE);
    gtk_widget_set_can_focus(a->del_button, FALSE);
    g_signal_connect(a->add_button, "clicked", G_CALLBACK(on_add), a);
    g_signal_connect(a->del_button, "clicked", G_CALLBACK(on_del), a);
    gtk_box_pack_start(GTK_BOX(eh), a->obj_entry, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(eh), a->add_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ob), eh, FALSE, FALSE, 0);
    GtkWidget *dh2 = gtk_hbox_new(FALSE, 0);
    gtk_box_pack_end(GTK_BOX(dh2), a->del_button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ob), dh2, FALSE, FALSE, 0);
    GtkWidget *cb = gtk_hbox_new(FALSE, 6);
    a->clones_check = check(_("Clones de cada uno"), a, 0);
    gtk_widget_set_tooltip_text(a->clones_check, _("Órbitas sacadas de la covarianza del JPL, con semilla fija (no en 2 cuerpos)"));
    a->clones_spin = gtk_spin_button_new_with_range(1, MC_CLONES_MAX_RUN, 1);
    gtk_entry_set_width_chars(GTK_ENTRY(a->clones_spin), 3);
    g_signal_connect(a->clones_spin, "value-changed", ch, a);
    gtk_box_pack_start(GTK_BOX(cb), a->clones_check, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(cb), a->clones_spin, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ob), cb, FALSE, FALSE, 0);
    a->ng_check = check(_("Fuerzas no gravitacionales del JPL"), a, 0);
    gtk_widget_set_tooltip_text(a->ng_check, _("A1, A2 y A3 de Marsden–Sekanina–Yeomans (Yarkovsky como A2 en los asteroides), "
                                               "cuando el JPL los publica (no en 2 cuerpos)"));
    gtk_box_pack_start(GTK_BOX(ob), a->ng_check, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(rv), app_frame(_("Objetos"), ob), FALSE, FALSE, 0);

    /* los perturbadores: ninguno (2 cuerpos), uno a elegir (3 cuerpos) o los elegidos (N cuerpos) */
    GtkWidget *pv = gtk_vbox_new(FALSE, 2);
    a->pert2_label = app_small_label(_("<small>Solo el Sol: la órbita es una cónica fija.</small>"));
    gtk_widget_set_no_show_all(a->pert2_label, TRUE);
    gtk_box_pack_start(GTK_BOX(pv), a->pert2_label, FALSE, FALSE, 0);
    a->pert3_box = gtk_vbox_new(FALSE, 2);
    gtk_widget_set_no_show_all(a->pert3_box, TRUE);
    gtk_box_pack_start(GTK_BOX(a->pert3_box), app_small_label(_("<small>El planeta del problema de 3 cuerpos:</small>")), FALSE, FALSE, 0);
    GtkWidget *t3 = gtk_table_new(3, 3, TRUE);
    for (int i = 0; i < MC_NPLANETS; i++) {
        a->p3_radio[i] = i ? gtk_radio_button_new_with_label_from_widget(GTK_RADIO_BUTTON(a->p3_radio[0]), _(MC_BODIES[MC_PLANET_IDS[i]].name))
                           : gtk_radio_button_new_with_label(NULL, _(MC_BODIES[MC_PLANET_IDS[i]].name));
        gtk_widget_set_can_focus(a->p3_radio[i], FALSE);
        g_signal_connect(a->p3_radio[i], "toggled", ch, a);
        gtk_table_attach_defaults(GTK_TABLE(t3), a->p3_radio[i], i / 3, i / 3 + 1, i % 3, i % 3 + 1);
    }
    gtk_box_pack_start(GTK_BOX(a->pert3_box), t3, FALSE, FALSE, 0);
    a->circ_check = check(_("en órbita circular (el restringido circular)"), a, 0);
    gtk_label_set_line_wrap(GTK_LABEL(gtk_bin_get_child(GTK_BIN(a->circ_check))), TRUE);
    gtk_widget_set_size_request(gtk_bin_get_child(GTK_BIN(a->circ_check)), 250, -1);
    gtk_widget_set_tooltip_text(a->circ_check, _("Con la constante de Jacobi y las curvas de velocidad cero; si no, el planeta "
                                                 "en su órbita real"));
    gtk_box_pack_start(GTK_BOX(a->pert3_box), a->circ_check, FALSE, FALSE, 0);
    gtk_widget_show_all(t3);
    gtk_box_pack_start(GTK_BOX(pv), a->pert3_box, FALSE, FALSE, 0);
    a->pertn_box = gtk_vbox_new(FALSE, 2);
    gtk_widget_set_no_show_all(a->pertn_box, TRUE);
    GtkWidget *pt = gtk_table_new(3, 3, TRUE);
    for (int i = 0; i < MC_NPLANETS; i++) {
        a->pert[i] = check(_(MC_BODIES[MC_PLANET_IDS[i]].name), a, 0);
        gtk_table_attach_defaults(GTK_TABLE(pt), a->pert[i], i / 3, i / 3 + 1, i % 3, i % 3 + 1);
    }
    gtk_box_pack_start(GTK_BOX(a->pertn_box), pt, FALSE, FALSE, 0);
    a->moon_check = check(_("Tierra y Luna por separado"), a, 0);
    gtk_widget_set_tooltip_text(a->moon_check, _("Si no, el baricentro Tierra–Luna (más rápido; alcanza lejos de la Tierra)"));
    gtk_box_pack_start(GTK_BOX(a->pertn_box), a->moon_check, FALSE, FALSE, 0);
    a->horizons_check = check(_("Planetas del comienzo desde Horizons"), a, 0);
    gtk_widget_set_tooltip_text(a->horizons_check, _("DE440 del JPL (con red); si no, VSOP87A y ELP/MPP02"));
    gtk_box_pack_start(GTK_BOX(a->pertn_box), a->horizons_check, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(pv), a->pertn_box, FALSE, FALSE, 0);
    /* que show_all muestre lo de adentro; cuál de los tres se ve lo decide update_sensitivity */
    GList *kids = gtk_container_get_children(GTK_CONTAINER(a->pert3_box));
    for (GList *l = kids; l; l = l->next) gtk_widget_show_all(l->data);
    g_list_free(kids);
    kids = gtk_container_get_children(GTK_CONTAINER(a->pertn_box));
    for (GList *l = kids; l; l = l->next) gtk_widget_show_all(l->data);
    g_list_free(kids);
    gtk_box_pack_start(GTK_BOX(rv), app_frame(_("Perturbadores"), pv), FALSE, FALSE, 0);

    /* los parámetros de integración */
    GtkWidget *ib = gtk_vbox_new(FALSE, 3);
    GtkWidget *yh = gtk_hbox_new(FALSE, 6);
    gtk_box_pack_start(GTK_BOX(yh), gtk_label_new(_("Tiempo de integración")), FALSE, FALSE, 0);
    a->years_spin = gtk_spin_button_new_with_range(0.01, 1e7, 10);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(a->years_spin), 2);
    gtk_entry_set_width_chars(GTK_ENTRY(a->years_spin), 8);
    g_signal_connect(a->years_spin, "value-changed", ch, a);
    gtk_box_pack_start(GTK_BOX(yh), a->years_spin, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(yh), gtk_label_new(_("años")), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ib), yh, FALSE, FALSE, 0);
    a->years_label = app_small_label("");
    gtk_widget_set_no_show_all(a->years_label, TRUE);
    gtk_box_pack_start(GTK_BOX(ib), a->years_label, FALSE, FALSE, 0);
    GtkWidget *dh = gtk_hbox_new(FALSE, 6);
    a->fwd_radio = gtk_radio_button_new_with_label(NULL, _("hacia adelante"));
    a->back_radio = gtk_radio_button_new_with_label_from_widget(GTK_RADIO_BUTTON(a->fwd_radio), _("hacia atrás"));
    gtk_widget_set_can_focus(a->fwd_radio, FALSE);
    gtk_widget_set_can_focus(a->back_radio, FALSE);
    g_signal_connect(a->back_radio, "toggled", ch, a);
    gtk_box_pack_start(GTK_BOX(dh), a->fwd_radio, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(dh), a->back_radio, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ib), dh, FALSE, FALSE, 0);
    GtkWidget *sh = gtk_hbox_new(FALSE, 6);
    gtk_box_pack_start(GTK_BOX(sh), gtk_label_new(_("Comienzo (JD):")), FALSE, FALSE, 0);
    a->start_entry = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(a->start_entry), 10);
    gtk_widget_set_tooltip_text(a->start_entry, _("Vacío: la época de la órbita del primer objeto. Las órbitas que vienen "
                                                  "en otra época se integran antes hasta el comienzo, con los planetas"));
    g_signal_connect(a->start_entry, "changed", ch, a);
    gtk_box_pack_start(GTK_BOX(sh), a->start_entry, TRUE, TRUE, 0);
    GtkWidget *now_b = tiny_button(_("Ahora"), _("La fecha juliana de este momento (TDB)"));
    g_signal_connect(now_b, "clicked", G_CALLBACK(on_start_now), a);
    gtk_box_pack_end(GTK_BOX(sh), now_b, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ib), sh, FALSE, FALSE, 0);
    /* el integrador: solo el nombre; para qué sirve cada uno está en Ayuda → Referencias. Los simplécticos se ven
     * pero no se pueden elegir hasta la 0.2. */
    static const char *INTEG[3] = { N_("IAS15 (adaptativo)"), N_("Wisdom–Holman (en la 0.2)"), N_("Híbrido de Mercury (en la 0.2)") };
    GtkListStore *im = gtk_list_store_new(2, G_TYPE_STRING, G_TYPE_BOOLEAN);
    for (int k = 0; k < 3; k++) {
        GtkTreeIter it;
        gtk_list_store_append(im, &it);
        gtk_list_store_set(im, &it, 0, _(INTEG[k]), 1, k == 0, -1);
    }
    a->integ_combo = gtk_combo_box_new_with_model(GTK_TREE_MODEL(im));
    g_object_unref(im);
    GtkCellRenderer *ir = gtk_cell_renderer_text_new();
    gtk_cell_layout_pack_start(GTK_CELL_LAYOUT(a->integ_combo), ir, TRUE);
    gtk_cell_layout_set_attributes(GTK_CELL_LAYOUT(a->integ_combo), ir, "text", 0, "sensitive", 1, NULL);
    gtk_combo_box_set_active(GTK_COMBO_BOX(a->integ_combo), 0);
    gtk_widget_set_can_focus(a->integ_combo, FALSE);
    gtk_widget_set_tooltip_text(a->integ_combo, _("Para qué sirve cada integrador: Ayuda → Referencias y algoritmos"));
    GtkWidget *ih = gtk_hbox_new(FALSE, 6);
    gtk_box_pack_start(GTK_BOX(ih), gtk_label_new(_("Integrador")), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ih), a->integ_combo, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(ib), ih, FALSE, FALSE, 0);
    GtkWidget *ph = gtk_hbox_new(FALSE, 6);
    gtk_box_pack_start(GTK_BOX(ph), label_left(_("Paso")), FALSE, FALSE, 0);
    a->step_spin = gtk_spin_button_new_with_range(0.001, 1e6, 0.1);
    gtk_entry_set_width_chars(GTK_ENTRY(a->step_spin), 9);
    gtk_widget_set_tooltip_text(a->step_spin, _("Viene con el máximo admitido; se puede bajar para más precisión, nunca subir"));
    g_signal_connect(a->step_spin, "value-changed", G_CALLBACK(on_step), a);
    gtk_box_pack_start(GTK_BOX(ph), a->step_spin, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ph), gtk_label_new(_("días")), FALSE, FALSE, 0);
    a->step_max = tiny_button(_("máx."), _("Volver al paso máximo"));
    g_signal_connect(a->step_max, "clicked", G_CALLBACK(on_step_max), a);
    gtk_box_pack_end(GTK_BOX(ph), a->step_max, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(ib), ph, FALSE, FALSE, 0);
    /* encuentros, eyección e hilos */
    GtkWidget *et = gtk_table_new(3, 3, FALSE);
    gtk_table_set_col_spacings(GTK_TABLE(et), 4);
    a->hill_spin = gtk_spin_button_new_with_range(0.5, 20, 0.5);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(a->hill_spin), 1);
    gtk_widget_set_tooltip_text(a->hill_spin, _("Se registra un encuentro cuando el objeto pasa a menos de tantos radios de Hill "
                                                "del planeta (3)"));
    g_signal_connect(a->hill_spin, "value-changed", ch, a);
    a->rmax_spin = gtk_spin_button_new_with_range(10, 1e6, 100);
    gtk_entry_set_width_chars(GTK_ENTRY(a->rmax_spin), 6);
    gtk_widget_set_tooltip_text(a->rmax_spin, _("El objeto se da por eyectado del Sistema Solar más allá de esta distancia "
                                                "del Sol (1000 ua)"));
    g_signal_connect(a->rmax_spin, "value-changed", ch, a);
    a->threads_spin = gtk_spin_button_new_with_range(1, g_get_num_processors(), 1);
    gtk_widget_set_tooltip_text(a->threads_spin, _("Los objetos y los clones no tienen masa: se reparten entre los hilos. "
                                                   "El resultado no depende de cuántos se usen. La integración va con prioridad "
                                                   "baja (nice)"));
    g_signal_connect(a->threads_spin, "value-changed", ch, a);
    gtk_table_attach(GTK_TABLE(et), label_left(_("Encuentros a")), 0, 1, 0, 1, GTK_FILL, 0, 0, 1);
    gtk_table_attach(GTK_TABLE(et), a->hill_spin, 1, 2, 0, 1, 0, 0, 0, 1);
    gtk_table_attach(GTK_TABLE(et), label_left(_("radios de Hill")), 2, 3, 0, 1, GTK_FILL, 0, 0, 1);
    gtk_table_attach(GTK_TABLE(et), label_left(_("Eyección a")), 0, 1, 1, 2, GTK_FILL, 0, 0, 1);
    gtk_table_attach(GTK_TABLE(et), a->rmax_spin, 1, 2, 1, 2, 0, 0, 0, 1);
    gtk_table_attach(GTK_TABLE(et), label_left(_("ua")), 2, 3, 1, 2, GTK_FILL, 0, 0, 1);
    gtk_table_resize(GTK_TABLE(et), 3, 3);
    gtk_table_attach(GTK_TABLE(et), label_left(_("Hilos")), 0, 1, 2, 3, GTK_FILL, 0, 0, 1);
    gtk_table_attach(GTK_TABLE(et), a->threads_spin, 1, 2, 2, 3, 0, 0, 0, 1);
    gtk_box_pack_start(GTK_BOX(ib), et, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(rv), app_frame(_("Parámetros de integración"), ib), FALSE, FALSE, 0);

    /* qué se guarda */
    GtkWidget *gb = gtk_vbox_new(FALSE, 2);
    GtkWidget *eh2 = gtk_hbox_new(FALSE, 6);
    gtk_box_pack_start(GTK_BOX(eh2), gtk_label_new(_("Cada")), FALSE, FALSE, 0);
    a->every_spin = gtk_spin_button_new_with_range(0.001, 1e7, 1);
    gtk_entry_set_width_chars(GTK_ENTRY(a->every_spin), 9);
    gtk_widget_set_tooltip_text(a->every_spin, _("Cada cuánto se guarda, independiente del paso del integrador pero nunca más "
                                                 "seguido que él. Viene con diez pasos (no más de 5000 muestras)"));
    g_signal_connect(a->every_spin, "value-changed", G_CALLBACK(on_every), a);
    gtk_box_pack_start(GTK_BOX(eh2), a->every_spin, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(eh2), gtk_label_new(_("días")), FALSE, FALSE, 0);
    a->every_auto = tiny_button(_("auto"), _("Volver al intervalo propuesto"));
    g_signal_connect(a->every_auto, "clicked", G_CALLBACK(on_every_auto), a);
    gtk_box_pack_end(GTK_BOX(eh2), a->every_auto, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(gb), eh2, FALSE, FALSE, 0);
    GtkWidget *elh = gtk_hbox_new(FALSE, 6);
    gtk_box_pack_start(GTK_BOX(elh), gtk_label_new(_("Elementos:")), FALSE, FALSE, 0);
    a->elem_combo = gtk_combo_box_new_text();
    gtk_combo_box_append_text(GTK_COMBO_BOX(a->elem_combo), _("asteroidales (a e i ω Ω M)"));
    gtk_combo_box_append_text(GTK_COMBO_BOX(a->elem_combo), _("cometarios (q e i ω Ω T)"));
    gtk_combo_box_append_text(GTK_COMBO_BOX(a->elem_combo), _("todos (a q e i ω Ω M T)"));
    gtk_combo_box_append_text(GTK_COMBO_BOX(a->elem_combo), _("ninguno"));
    gtk_widget_set_tooltip_text(a->elem_combo, _("Como element.out de Mercury: a (o q) e i ω Ω M (o T); con «todos», e, i, ω y Ω "
                                                 "van una sola vez"));
    gtk_widget_set_can_focus(a->elem_combo, FALSE);
    g_signal_connect(a->elem_combo, "changed", ch, a);
    gtk_box_pack_start(GTK_BOX(elh), a->elem_combo, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(gb), elh, FALSE, FALSE, 0);
    /* en dos columnas; los elementos de los planetas se guardan siempre (planets.csv: los usan las vistas) */
    GtkWidget *ft = gtk_table_new(2, 2, TRUE);
    for (int k = 0; k < 3; k++) {
        a->f_check[k] = check(_(FIELD_LABELS[k]), a, 0);
        gtk_table_attach_defaults(GTK_TABLE(ft), a->f_check[k], k % 2, k % 2 + 1, k / 2, k / 2 + 1);
    }
    gtk_widget_set_tooltip_text(a->f_check[0], _("Posición y velocidad heliocéntricas (ua, ua/día; eclíptica J2000)"));
    gtk_widget_set_tooltip_text(a->f_check[1], _("La q más baja y la e más alta entre una muestra y la siguiente"));
    gtk_widget_set_tooltip_text(a->f_check[2], _("Parámetro de Tisserand respecto de Júpiter"));
    a->energy_check = check(_("Energía"), a, 0);
    gtk_widget_set_tooltip_text(a->energy_check, _("energy.csv: la energía del sistema y su error relativo"));
    gtk_table_attach_defaults(GTK_TABLE(ft), a->energy_check, 1, 2, 1, 2);
    gtk_box_pack_start(GTK_BOX(gb), ft, FALSE, FALSE, 0);
    GtkWidget *fh = gtk_hbox_new(FALSE, 6);
    gtk_box_pack_start(GTK_BOX(fh), gtk_label_new(_("Formato:")), FALSE, FALSE, 0);
    a->format_combo = gtk_combo_box_new_text();
    gtk_combo_box_append_text(GTK_COMBO_BOX(a->format_combo), _("CSV (texto)"));
    gtk_combo_box_append_text(GTK_COMBO_BOX(a->format_combo), _("binario, 64 bits"));
    gtk_combo_box_append_text(GTK_COMBO_BOX(a->format_combo), _("binario, 32 bits (la mitad)"));
    gtk_widget_set_can_focus(a->format_combo, FALSE);
    g_signal_connect(a->format_combo, "changed", ch, a);
    gtk_box_pack_start(GTK_BOX(fh), a->format_combo, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(gb), fh, FALSE, FALSE, 0);
    a->size_label = app_small_label("");
    gtk_box_pack_start(GTK_BOX(gb), a->size_label, FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(rv), app_frame(_("Guardar"), gb), FALSE, FALSE, 0);

    a->run_button = gtk_button_new();
    gtk_activatable_set_related_action(GTK_ACTIVATABLE(a->run_button), gtk_action_group_get_action(a->actions, "Run"));
    gtk_widget_set_can_focus(a->run_button, FALSE);
    gtk_box_pack_start(GTK_BOX(rv), a->run_button, FALSE, FALSE, 4);
}

void rp_build_bottom(App *a)
{
    GtkWidget *bot = gtk_hbox_new(FALSE, 6);
    gtk_container_set_border_width(GTK_CONTAINER(bot), 3);
    a->progress = gtk_progress_bar_new();
    gtk_widget_set_size_request(a->progress, 200, -1);
    gtk_box_pack_start(GTK_BOX(bot), a->progress, FALSE, FALSE, 4);
    a->progress_label = gtk_label_new(_("Sin integración en curso · año alcanzado, tiempo restante, encuentros, choques y "
                                        "eyecciones aparecen acá mientras integra"));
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
