/* Mechanica — línea de comandos sin ventana: lo mismo que la ventana, para lotes y para servidores sin pantalla.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "cli.h"
#include "settings.h"
#include "version.h"
#include "i18n.h"
#include "../core/consts.h"
#include "../core/ephem.h"
#include "../core/kepler.h"
#include "../core/orbit.h"
#include "../core/presets.h"
#include "../core/run.h"
#include "views.h"

#include <glib.h>
#include <glib/gstdio.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static const char *const ACTIONS[] = { "--help", "-h", "--version", "--examples", "--elements", "--run", "--new", NULL };

int mc_cli_wants(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        for (int k = 0; ACTIONS[k]; k++)
            if (!strcmp(argv[i], ACTIONS[k])) return 1;
    return 0;
}

static void usage(void)
{
    printf(_("Mechanica %s — integración numérica de 2, 3 y N cuerpos\n\n"
             "Sin opciones abre la ventana. Sin ventana:\n"
             "  mechanica --examples                     los ejemplos para estudiantes\n"
             "  mechanica --elements a e i Ω ω M         estado heliocéntrico (au, au/d) desde elementos (°)\n"
             "  mechanica --new OBJETO… [opciones]       baja las órbitas del JPL, arma la integración y la integra\n"
             "  mechanica --run integracion.json [--out DIR] integra una integración guardada\n"
             "  mechanica --version\n\n"
             "Opciones de --new:\n"
             "  --title NOMBRE       el nombre de la integración («Integración N»)\n"
             "  --catalog            los objetos del catálogo del MPC que viene con el programa (sin red ni covarianza)\n"
             "  --years N            años (negativo: hacia el pasado; 100). En 2 cuerpos no cuenta: un período\n"
             "  --start JD           comienzo (la época de la primera órbita)\n"
             "  --clones N           clones por objeto, desde la covarianza (0; hasta 100)\n"
             "  --lov                clones a lo largo de la línea de variaciones\n"
             "  --problem 2|3|n      2 cuerpos (el Sol), 3 cuerpos (el Sol y un planeta) o N cuerpos\n"
             "  --planet NOMBRE      el planeta del problema de 3 cuerpos (jupiter)\n"
             "  --real               en 3 cuerpos, el planeta en su órbita real (si no, circular)\n"
             "  --planets LISTA      perturbadores: mercury,venus,earth,mars,jupiter,saturn,uranus,neptune\n"
             "  --moon               la Tierra y la Luna por separado\n"
             "  --horizons           los planetas del comienzo desde Horizons (si no, VSOP87A/ELP)\n"
             "  --no-nongrav         sin las fuerzas no gravitacionales\n"
             "  --step DÍAS          paso del integrador; más chico que el recomendado para más precisión\n"
             "                       (el máximo: 1/20 del período más corto, 1/1000 en 2 cuerpos; en IAS15, el paso máximo)\n"
             "  --every DÍAS         cada cuánto guardar, nunca menos que el paso (diez pasos, no más de 5000 muestras)\n"
             "  --save LISTA         ast,com,xyz,ext,tj: elementos asteroidales, cometarios, x y z vx vy vz,\n"
             "                       q mínima y e máxima, T_J (ast,ext,tj)\n"
             "  --format csv|f64|f32 archivos de texto o binarios\n"
             "  --no-planet-elements sin planets.csv (lo usan las vistas Órbitas, Rotante y Resonancias)\n"
             "  --no-energy          sin energy.csv\n"
             "  --threads N          hilos (todos)\n"
             "  --estimate           solo calcular el espacio en disco y armar run.json\n"
             "  --out DIR            carpeta de la integración (%s/runs/…)\n"),
           MC_VERSION, mc_data_dir());
}

static int examples(void)
{
    for (int i = 0; i < MC_NPRESETS; i++) {
        const McPreset *p = &MC_PRESETS[i];
        printf("%-28s %8.0f %s  %3d %s  (%s)\n  %s\n", _(p->label), p->years, _("años"), p->clones, _("clones"), p->query,
               _(p->about));
    }
    return 0;
}

static int elements(int argc, char **argv, int at)
{
    if (at + 6 >= argc) { fprintf(stderr, _("mechanica: --elements necesita a e i Ω ω M\n")); return 2; }
    double v[6];
    for (int k = 0; k < 6; k++) {
        char *end;
        v[k] = strtod(argv[at + 1 + k], &end);
        if (*end) { fprintf(stderr, _("mechanica: número no válido: %s\n"), argv[at + 1 + k]); return 2; }
    }
    double s[6];
    mc_state_from_elements(MC_GM_SUN, v[0], v[1], v[2] * MC_DEG, v[3] * MC_DEG, v[4] * MC_DEG, v[5] * MC_DEG, s);
    McOsc o = mc_elements(MC_GM_SUN, s);
    printf("x  %+.12f %+.12f %+.12f au\n", s[0], s[1], s[2]);
    printf("v  %+.12f %+.12f %+.12f au/d\n", s[3], s[4], s[5]);
    printf("q %.9f au  Q %.9f au  T_J %.4f\n", o.q, mc_aphelion(&o), mc_tisserand(o.a, o.e, o.i, 5.2026));
    if (o.a > 0) printf(_("período %.3f días (%.4f años)\n"), mc_period(MC_GM_SUN, o.a), mc_period(MC_GM_SUN, o.a) / MC_YEAR_D);
    return 0;
}

/* ------------------------------------------------------------------ correr */

static McRunControl control;

static void on_signal(int sig) { (void)sig; control.cancelled = 1; }

#ifdef _WIN32
/* Windows no tiene SIGSTOP ni le manda SIGTERM a otro proceso: la ventana pide pausa o fin con archivos en la
 * carpeta de la corrida («pause», «stop»; runpanel.c), que este hilo mira dos veces por segundo. */
static const char *watch_dir;
static volatile int watch_done;

static int flag(const char *name, int remove_it)
{
    char *p = g_build_filename(watch_dir, name, NULL);
    int on = g_file_test(p, G_FILE_TEST_EXISTS);
    if (on && remove_it) g_remove(p);
    g_free(p);
    return on;
}

static gpointer watch_flags(gpointer data)
{
    (void)data;
    flag("stop", 1);
    flag("pause", 1);
    while (!watch_done) {
        if (flag("stop", 1)) control.cancelled = 1;
        control.paused = flag("pause", 0);
        g_usleep(500000);
    }
    flag("pause", 1);
    return NULL;
}
#endif

typedef struct { const char *dir; double last; int tty; } Prog;

static void human_size(double b, char *out, size_t n)
{
    if (b >= 1e9) snprintf(out, n, "%.2f GB", b / 1e9);
    else if (b >= 1e6) snprintf(out, n, "%.1f MB", b / 1e6);
    else snprintf(out, n, "%.0f kB", b / 1e3);
}

static void human_time(double s, char *out, size_t n)
{
    if (s < 0) snprintf(out, n, "?");
    else if (s < 90) snprintf(out, n, "%.0f s", s);
    else if (s < 5400) snprintf(out, n, "%.0f min", s / 60);
    else snprintf(out, n, "%.1f h", s / 3600);
}

/* El avance: en la terminal y en el archivo «status» de la carpeta, que lee la ventana. */
static void progress(void *ctx, const McProgress *p)
{
    Prog *g = ctx;
    char path[2048], tmp[2100];
    snprintf(path, sizeof path, "%s/status", g->dir);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (f) {
        fprintf(f, "phase=%s\njd=%.6f\nfraction=%.6f\nactive=%d\ntotal=%d\nencounters=%d\ncollisions=%d\nejections=%d\n"
                   "sun=%d\nwall_s=%.1f\neta_s=%.1f\npid=%ld\n",
                p->phase, p->jd, p->fraction, p->active, p->total, p->encounters, p->collisions, p->ejections,
                p->sun_impacts, p->wall_s, p->eta_s, (long)getpid());
        fclose(f);
        rename(tmp, path);
    }
    if (p->wall_s - g->last < 1.0 && strcmp(p->phase, "done")) return;
    g->last = p->wall_s;
    char eta[32];
    human_time(p->eta_s, eta, sizeof eta);
    double year = 2000.0 + (p->jd - MC_J2000) / MC_YEAR_D;
    fprintf(stderr, _("%s%5.1f %%  año %.1f  activas %d/%d  encuentros %d  choques %d  eyecciones %d  falta %s%s"),
            g->tty ? "\r" : "", 100 * p->fraction, year, p->active, p->total, p->encounters, p->collisions + p->sun_impacts,
            p->ejections, eta, g->tty ? "   " : "\n");
    if (!strcmp(p->phase, "done") && g->tty) fputc('\n', stderr);
}

static void print_plan(const McRunConfig *c)
{
    int who;
    double rec = mc_run_recommended_step(c, &who);
    const char *of = who >= MC_NBODIES ? c->objects[who - MC_NBODIES].name : who >= 0 ? _(MC_BODIES[who].name) : "?";
    printf(c->problem == MC_PROBLEM_TWO ? _("Paso: %.4g días (máximo %.4g: 1/1000 del período de %s; en IAS15 es el paso máximo)\n")
                                        : _("Paso: %.4g días (máximo %.4g: 1/20 del período de %s; en IAS15 es el paso máximo)\n"),
           mc_run_step(c), rec, of);
    if (c->step_days > rec) printf(_("  El paso pedido (%.4g días) es más largo que el máximo: se usa el máximo.\n"), c->step_days);
    if (c->out.interval_days > 0 && c->out.interval_days < mc_run_step(c))
        printf(_("  La salida pedida (cada %.4g días) es más fina que el paso: se guarda en cada paso.\n"), c->out.interval_days);
    char sz[32];
    human_size(mc_run_estimate_bytes(c), sz, sizeof sz);
    printf(_("%d objetos, %d partículas, %d muestras cada %.4g días, %d columnas → unos %s en disco\n"), c->nobjects,
           mc_run_particles(c), mc_run_samples(c), mc_run_interval(c),
           mc_run_columns(c->out.fields), sz);
}

/* Los planetas del comienzo desde Horizons (DE440/441); los que no lleguen salen de VSOP87A/ELP. */
static void fetch_horizons(McRunConfig *c)
{
    if (!c->want_horizons || c->have_planet_states || c->problem != MC_PROBLEM_N) return;
    char err[2048], url[1024];
    double jd = mc_run_t0(c);
    McPerturbers p = mc_run_perturbers(c);
    McBodyId ids[MC_NBODIES];
    double gms[MC_NBODIES];
    int nb = mc_perturbers_bodies(&p, ids, gms);
    for (int b = 0; b < MC_NBODIES; b++) c->planet_states[b][0] = NAN;
    for (int k = 1; k < nb; k++) {
        mc_horizons_url(ids[k], jd, url, sizeof url);
        printf(_("Horizons: %s… "), _(MC_BODIES[ids[k]].name));
        fflush(stdout);
        char *txt = mc_fetch(url, err, sizeof err);
        if (!txt || mc_horizons_parse(txt, c->planet_states[ids[k]]) < 0) {
            printf(_("no (se usa VSOP87A/ELP)\n"));
            c->planet_states[ids[k]][0] = NAN;
        } else { printf("ok\n"); c->have_planet_states = 1; }
        g_free(txt);
    }
}

static int run_config(McRunConfig *c, const char *dir)
{
    char e[1300];
    char *eph = g_build_filename(app_datadir(), "ephem", NULL);
    mc_ephem_set_dir(eph);
    g_free(eph);
    if (mc_ephem_load(e, sizeof e) < 0) { fprintf(stderr, "mechanica: %s\n", e); return 1; }
    g_mkdir_with_parents(dir, 0755);
    fetch_horizons(c);
    char *rj = g_build_filename(dir, "run.json", NULL);
    mc_run_config_write(c, rj);
    g_free(rj);
    print_plan(c);
    printf(_("Carpeta: %s\n"), dir);
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    Prog g = { dir, -10, isatty(2) };
#ifdef _WIN32
    watch_dir = dir;
    watch_done = 0;
    GThread *w = g_thread_new("flags", watch_flags, NULL);
#endif
    int rc = mc_run(c, dir, &control, progress, &g, e, sizeof e);
#ifdef _WIN32
    watch_done = 1;
    g_thread_join(w);
#endif
    if (rc < 0) { fprintf(stderr, "mechanica: %s\n", e); return 1; }
    printf(rc == 1 ? _("Integración detenida; lo integrado quedó guardado.\n") : _("Listo.\n"));
    return rc == 1 ? 3 : 0;
}

static char *default_dir(const char *name)
{
    char stamp[32], clean[64];
    time_t now = time(NULL);
    strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", localtime(&now));
    int k = 0;
    for (const char *p = name; *p && k < 40; p++)
        clean[k++] = g_ascii_isalnum(*p) || *p == '-' ? *p : '_';
    clean[k] = 0;
    char *leaf = g_strdup_printf("%s-%s", stamp, clean);
    char *d = g_build_filename(mc_data_dir(), "runs", leaf, NULL);
    g_free(leaf);
    return d;
}

static McBodyId body_key(const char *k)
{
    for (int b = 0; b < MC_NBODIES; b++) if (!g_ascii_strcasecmp(MC_BODIES[b].key, k)) return (McBodyId)b;
    return MC_NBODIES;
}

static int new_run(int argc, char **argv, int at)
{
    McRunConfig c;
    mc_run_config_default(&c);
    GPtrArray *queries = g_ptr_array_new();
    const char *out = NULL;
    int clones = 0, lov = 0, horizons = 0, no_ng = 0, estimate = 0, from_catalog = 0;
    for (int i = at + 1; i < argc; i++) {
        const char *a = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
#define NEED() do { if (!v) { fprintf(stderr, _("mechanica: %s necesita un valor\n"), a); return 2; } i++; } while (0)
        if (!strcmp(a, "--years")) { NEED(); c.years = atof(v); }
        else if (!strcmp(a, "--title")) { NEED(); snprintf(c.title, sizeof c.title, "%s", v); }
        else if (!strcmp(a, "--catalog")) from_catalog = 1;
        else if (!strcmp(a, "--no-planet-elements")) c.out.planets = 0;
        else if (!strcmp(a, "--step")) { NEED(); c.step_days = atof(v); }
        else if (!strcmp(a, "--start")) { NEED(); c.start = atof(v); }
        else if (!strcmp(a, "--clones")) { NEED(); clones = atoi(v); }
        else if (!strcmp(a, "--lov")) lov = 1;
        else if (!strcmp(a, "--problem")) {
            NEED();
            c.problem = v[0] == '2' ? MC_PROBLEM_TWO : v[0] == '3' ? MC_PROBLEM_THREE : MC_PROBLEM_N;
        } else if (!strcmp(a, "--planet")) {
            NEED();
            McBodyId b = body_key(v);
            if (b == MC_NBODIES || b == MC_SUN) { fprintf(stderr, _("mechanica: planeta desconocido: %s\n"), v); return 2; }
            c.planet3 = b;
        } else if (!strcmp(a, "--real")) c.circular3 = 0;
        else if (!strcmp(a, "--planets")) {
            NEED();
            c.perturbers.planets = 0;
            char **p = g_strsplit(v, ",", -1);
            for (int k = 0; p[k]; k++) {
                if (!p[k][0]) continue;
                McBodyId b = body_key(p[k]);
                if (b == MC_EMB) b = MC_EARTH;
                if (b == MC_NBODIES || b == MC_SUN || b == MC_MOON) {
                    fprintf(stderr, _("mechanica: planeta desconocido: %s\n"), p[k]);
                    g_strfreev(p);
                    return 2;
                }
                c.perturbers.planets |= 1u << b;
            }
            g_strfreev(p);
        } else if (!strcmp(a, "--moon")) c.perturbers.moon = 1;
        else if (!strcmp(a, "--horizons")) horizons = 1;
        else if (!strcmp(a, "--no-nongrav")) no_ng = 1;
        else if (!strcmp(a, "--every")) { NEED(); c.out.interval_days = atof(v); }
        else if (!strcmp(a, "--save")) {
            NEED();
            c.out.fields = 0;
            if (strstr(v, "ast")) c.out.fields |= MC_OUT_ASTEROIDAL;
            if (strstr(v, "com")) c.out.fields |= MC_OUT_COMETARY;
            if (strstr(v, "xyz")) c.out.fields |= MC_OUT_CARTESIAN;
            if (strstr(v, "ext")) c.out.fields |= MC_OUT_EXTREMES;
            if (strstr(v, "tj")) c.out.fields |= MC_OUT_TISSERAND;
        } else if (!strcmp(a, "--format")) {
            NEED();
            c.out.format = !strcmp(v, "f64") ? MC_FORMAT_BIN64 : !strcmp(v, "f32") ? MC_FORMAT_BIN32 : MC_FORMAT_CSV;
        } else if (!strcmp(a, "--planet-elements")) c.out.planets = 1;
        else if (!strcmp(a, "--no-energy")) c.out.energy = 0;
        else if (!strcmp(a, "--threads")) { NEED(); c.threads = atoi(v); }
        else if (!strcmp(a, "--estimate")) estimate = 1;
        else if (!strcmp(a, "--out")) { NEED(); out = v; }
        else if (!strcmp(a, "--data")) { NEED(); }
        else if (a[0] == '-' && a[1] == '-') { fprintf(stderr, _("mechanica: opción desconocida: %s\n"), a); return 2; }
        else g_ptr_array_add(queries, (gpointer)a);
#undef NEED
    }
    if (!queries->len) { fprintf(stderr, _("mechanica: --new necesita al menos un objeto (\"1P\", \"99942\", \"2024 YR4\")\n")); return 2; }
    if (clones < 0) clones = 0;
    if (clones > MC_CLONES_MAX_RUN) clones = MC_CLONES_MAX_RUN;
    c.gr = c.problem == MC_PROBLEM_N;
    c.objects = calloc(queries->len, sizeof(McObjectSpec));
    char err[2048], url[1024];
    for (guint k = 0; k < queries->len; k++) {
        const char *q = g_ptr_array_index(queries, k);
        if (from_catalog) {
            int n;
            const CatEntry *cat = catalog_get(&n, NULL), *hit = NULL;
            /* primero el nombre o la designación exactos, después lo que sigue a «/» (cometas) y a « » (asteroides) */
            for (int pass = 0; pass < 3 && !hit; pass++)
                for (int j = 0; cat && j < n && !hit; j++) {
                    const char *nm = cat[j].name, *x = pass == 1 ? strchr(nm, '/') : pass == 2 ? strchr(nm, ' ') : NULL;
                    if (pass == 0 ? !g_ascii_strcasecmp(nm, q) || !g_ascii_strcasecmp(cat[j].query, q)
                                  : x && !g_ascii_strcasecmp(x + 1, q))
                        hit = &cat[j];
                }
            if (!hit) { fprintf(stderr, _("mechanica: «%s» no está en el catálogo del MPC\n"), q); return 1; }
            McObjectSpec *s = &c.objects[c.nobjects++];
            snprintf(s->name, sizeof s->name, "%s", hit->name);
            snprintf(s->des, sizeof s->des, "%s", hit->query);
            s->comet = catalog_is_comet(hit->cls);
            s->orbit.epoch = hit->epoch; s->orbit.q = hit->q; s->orbit.e = hit->e; s->orbit.tp = hit->tp;
            s->orbit.node = hit->node; s->orbit.peri = hit->peri; s->orbit.i = hit->i;
            s->ng_years = NAN;
            printf(_("%s (catálogo del MPC), época JD %.1f, q=%.6f e=%.6f i=%.4f°\n"), hit->name, hit->epoch, hit->q, hit->e, hit->i);
            continue;
        }
        mc_sbdb_url(q, url, sizeof url);
        printf(_("SBDB: %s… "), q);
        fflush(stdout);
        char *txt = mc_fetch(url, err, sizeof err);
        if (!txt) { printf("\n"); fprintf(stderr, "mechanica: %s\n", err); return 1; }
        McSbdbObject so;
        int rc = mc_sbdb_parse(txt, &so, err, sizeof err);
        g_free(txt);
        if (rc == -2) {
            printf("\n");
            fprintf(stderr, _("mechanica: «%s» coincide con varios objetos; elegí uno:\n%s\n"), q, err);
            return 1;
        }
        if (rc < 0) { printf("\n"); fprintf(stderr, "mechanica: %s: %s\n", q, err); return 1; }
        McObjectSpec *s = &c.objects[c.nobjects++];
        snprintf(s->name, sizeof s->name, "%s", so.name);
        snprintf(s->des, sizeof s->des, "%s", so.des);
        s->comet = so.comet;
        s->orbit = so.orbit;
        s->clones = so.orbit.ncov >= 6 ? clones : 0;
        s->clone_mode = lov ? MC_CLONES_LOV : MC_CLONES_RANDOM;
        s->use_ng = !no_ng;
        s->ng_years = NAN;
        printf(_("%s, época JD %.1f, q=%.6f e=%.6f i=%.4f°%s%s\n"), so.name, so.orbit.epoch, so.orbit.q, so.orbit.e,
               so.orbit.i, so.orbit.ncov >= 6 ? _(", con covarianza") : _(", sin covarianza (sin clones)"),
               so.orbit.has_ng ? _(", con fuerzas no gravitacionales") : "");
    }
    c.want_horizons = horizons && c.problem == MC_PROBLEM_N;
    char *dir = out ? g_strdup(out) : default_dir(c.objects[0].des[0] ? c.objects[0].des : c.objects[0].name);
    int rc = 0;
    if (estimate) {
        g_mkdir_with_parents(dir, 0755);
        char *rj = g_build_filename(dir, "run.json", NULL);
        mc_run_config_write(&c, rj);
        print_plan(&c);
        printf(_("Sin integrar: %s\n"), rj);
        g_free(rj);
    } else rc = run_config(&c, dir);
    g_free(dir);
    g_ptr_array_free(queries, TRUE);
    mc_run_config_free(&c);
    return rc;
}

static int run_file(int argc, char **argv, int at)
{
    if (at + 1 >= argc) { fprintf(stderr, _("mechanica: --run necesita un archivo run.json\n")); return 2; }
    const char *file = argv[at + 1], *out = NULL;
    int estimate = 0;
    for (int i = at + 2; i < argc; i++) {
        if (!strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "--estimate")) estimate = 1;
    }
    McRunConfig c;
    char err[1024];
    if (mc_run_config_read(&c, file, err, sizeof err) < 0) { fprintf(stderr, "mechanica: %s\n", err); return 1; }
    if (estimate) { print_plan(&c); mc_run_config_free(&c); return 0; }
    /* por omisión, la carpeta del run.json */
    char *dir = out ? g_strdup(out) : g_path_get_dirname(file);
    int rc = run_config(&c, dir);
    g_free(dir);
    mc_run_config_free(&c);
    return rc;
}

int mc_cli_run(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--help") || !strcmp(a, "-h")) { usage(); return 0; }
        if (!strcmp(a, "--version")) { printf("Mechanica %s\n", MC_VERSION); return 0; }
        if (!strcmp(a, "--examples")) return examples();
        if (!strcmp(a, "--elements")) return elements(argc, argv, i);
        if (!strcmp(a, "--new")) return new_run(argc, argv, i);
        if (!strcmp(a, "--run")) return run_file(argc, argv, i);
    }
    usage();
    return 2;
}
