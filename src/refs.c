/* Mechanica — Ayuda → Referencias: los algoritmos, las fórmulas y los trabajos en que se apoya cada cálculo, con la
 * cita de cada uno. Lo que explica se traduce; las citas no (van como en la bibliografía).
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "app.h"
#include "i18n.h"

#include <string.h>

typedef struct {
    const char *title;   /* N_() */
    const char *body;    /* N_(), con marcado de Pango */
    const char *refs;    /* las citas, sin traducir; una por línea */
} Ref;

typedef struct { const char *name; const Ref *r; int n; } Section;

static const Ref CHOOSE[] = {
    { N_("IAS15 · adaptativo, orden 15"),
      N_("Preciso hasta el redondeo de la máquina, también en encuentros muy cercanos e impactos. El más lento. Para años a "
         "miles de años: NEO, cometas, clones. Es el que usa Mechanica hoy."),
      "" },
    { N_("Wisdom–Holman · simpléctico, paso fijo (en la 0.2)"),
      N_("El más rápido (decenas de veces), para 10⁵–10⁶ años sin encuentros cercanos: cinturón principal, troyanos, "
         "transneptunianos. Si un objeto se acerca a un planeta, el error crece."),
      "" },
    { N_("Híbrido de Mercury · simpléctico + IAS15 (en la 0.2)"),
      N_("Wisdom–Holman lejos de los planetas e IAS15 dentro de unos radios de Hill: rápido y resuelve bien los encuentros. "
         "Para cometas, NEO y centauros en 10⁴–10⁶ años."),
      "" },
};

static const Ref INTEGRATION[] = {
    { N_("IAS15"),
      N_("El integrador de todas las integraciones: Gauss–Radau de orden 15, predictor–corrector, con paso adaptativo elegido "
         "para que el error de truncamiento quede debajo del redondeo de la máquina. El tiempo se lleva como suma "
         "compensada de dos números. El paso se elige con el criterio de Pham, Rein y Spiegel (aceleración, jerk y "
         "snap), que no se traba en los encuentros cercanos."),
      "Rein, H. & Spiegel, D. S. 2015, MNRAS 446, 1424\n"
      "Pham, D., Rein, H. & Spiegel, D. S. 2024, Open J. Astrophys. 7, doi:10.21105/astro.2401.02849\n"
      "Everhart, E. 1985, in Dynamics of Comets (IAU Coll. 83), Reidel, 185\n"
      "Kahan, W. 1965, Comm. ACM 8, 40" },
    { N_("Planetas con salida densa"),
      N_("El Sol y los planetas se integran juntos con IAS15 y cada paso guarda su polinomio de interpolación. Cada objeto "
         "y cada clon es una partícula sin masa con su propio IAS15 que lee de ahí las posiciones de los planetas; por "
         "eso el resultado no depende de cuántos hilos se usen. Mercurio y Venus, si no se integran, se suman al Sol."),
      "Orbit Lab (Sculptor Astro Soft), engine/Planets.kt" },
    { N_("Época común"),
      N_("Las órbitas que vienen en otra época se llevan al comienzo de la integración, integrándolas antes con los planetas "
         "de empezar."),
      "" },
    { N_("Encuentros, choques y eyección"),
      N_("Se registra un encuentro dentro de 3 radios de Hill, r<sub>H</sub> = a (m / 3M)<sup>1/3</sup>. La distancia "
         "mínima se refina por sección áurea sobre el polinomio del paso. Choque: dentro del radio físico del planeta o "
         "del Sol; eyección: más allá de r<sub>máx</sub>."),
      "Murray, C. D. & Dermott, S. F. 1999, Solar System Dynamics, Cambridge Univ. Press\n"
      "Kiefer, J. 1953, Proc. Amer. Math. Soc. 4, 502" },
};

static const Ref FORCES[] = {
    { N_("Relatividad (1PN del Sol)"),
      N_("El término post-newtoniano del Sol para una partícula de prueba, siempre en N cuerpos:\n"
         "a = GM / (c² r³) [ (4GM/r − v²) <b>r</b> + 4 (<b>r</b>·<b>v</b>) <b>v</b> ]"),
      "Anderson, J. D. et al. 1975, ApJ 200, 221\n"
      "Benítez, F. & Gallardo, T. 2008, Celest. Mech. Dyn. Astron. 101, 289" },
    { N_("Fuerzas no gravitacionales"),
      N_("El modelo de Marsden–Sekanina–Yeomans con los A1, A2 y A3 que publica el JPL:\n"
         "a = g(r) (A1 <b>r̂</b> + A2 <b>t̂</b> + A3 <b>n̂</b>), g(r) = α (r/r₀)<sup>−m</sup> (1 + (r/r₀)<sup>n</sup>)<sup>−k</sup>\n"
         "con α = 0.1112620426, r₀ = 2.808 ua, m = 2.15, n = 5.093, k = 4.6142 (sublimación del hielo de agua). En los "
         "asteroides, el efecto Yarkovsky como A2 con g = (1 ua / r)²."),
      "Marsden, B. G., Sekanina, Z. & Yeomans, D. K. 1973, AJ 78, 211\n"
      "Farnocchia, D. et al. 2013, Icarus 224, 1" },
};

static const Ref EPHEM[] = {
    { N_("Planetas sin red: VSOP87A"),
      N_("Las posiciones heliocéntricas de los planetas al comienzo, truncadas para 1900–2100 (data/ephem/)."),
      "Bretagnon, P. & Francou, G. 1988, A&A 202, 309" },
    { N_("La Luna: ELP/MPP02"),
      N_("La posición de la Luna cuando la Tierra y la Luna van por separado."),
      "Chapront, J. & Francou, G. 2003, A&A 404, 735" },
    { N_("Masas y planetas con red: DE440 y Horizons"),
      N_("Los GM de los cuerpos son los de DE440. Con red, los estados de partida se piden a Horizons del JPL."),
      "Park, R. S. et al. 2021, AJ 161, 105\n"
      "Giorgini, J. D. et al. 1996, BAAS 28, 1158" },
    { N_("Unidades y tiempo"),
      N_("au = 149 597 870.7 km, día de 86 400 s, año juliano de 365.25 días, J2000 = JD 2451545.0 (TDB). De la fecha "
         "juliana al calendario gregoriano, como en Meeus."),
      "IAU 2012, Resolution B2\n"
      "Meeus, J. 1998, Astronomical Algorithms, 2nd ed., Willmann-Bell, ch. 7" },
};

static const Ref ORBITS[] = {
    { N_("Elementos y estado"),
      N_("Elementos osculadores ↔ posición y velocidad, para elipses, parábolas e hipérbolas. La ecuación de Kepler "
         "(elíptica e hiperbólica) se resuelve por Newton–Raphson."),
      "Murray, C. D. & Dermott, S. F. 1999, Solar System Dynamics, ch. 2" },
    { N_("Parámetro de Tisserand"),
      N_("T<sub>P</sub> = a<sub>P</sub>/a + 2 cos i √(a (1 − e²) / a<sub>P</sub>); T<sub>J</sub> respecto de Júpiter."),
      "Tisserand, F. 1896, Traité de mécanique céleste, t. IV, Gauthier-Villars\n"
      "Murray, C. D. & Dermott, S. F. 1999, Solar System Dynamics, ch. 3" },
    { N_("Clones al azar dentro de la elipse de incertidumbre"),
      N_("x = x̄ + L z, con L el factor de Cholesky de la covarianza del SBDB y z normales de Box–Muller sobre "
         "xoshiro256** con semilla fija (la integración se puede repetir)."),
      "Box, G. E. P. & Muller, M. E. 1958, Ann. Math. Stat. 29, 610\n"
      "Blackman, D. & Vigna, S. 2021, ACM Trans. Math. Softw. 47(4), 36" },
    { N_("Clones sobre el eje mayor de la elipse"),
      N_("Repartidos de −3σ a +3σ a lo largo del vector propio de mayor valor propio de la covarianza normalizada (la "
         "línea de variaciones), calculado por rotaciones de Jacobi."),
      "Milani, A. et al. 2005, A&A 431, 729\n"
      "Press, W. H. et al. 2007, Numerical Recipes, 3rd ed., Cambridge Univ. Press, §11.1" },
};

static const Ref VIEWS[] = {
    { N_("Problema restringido de 3 cuerpos (Rotante)"),
      N_("El objeto en el sistema que gira con el planeta, con origen en el baricentro. Constante de Jacobi "
         "C = 2Ω − v², Ω = (x² + y²)/2 + (1 − μ)/r₁ + μ/r₂, en unidades del radio de la órbita del planeta, su "
         "movimiento medio y la masa total. Puntos de Lagrange L1–L3 por Newton–Raphson, L4 y L5 en los triángulos "
         "equiláteros. Las curvas de velocidad cero 2Ω = C se trazan por marching squares."),
      "Murray, C. D. & Dermott, S. F. 1999, Solar System Dynamics, ch. 3\n"
      "Lorensen, W. E. & Cline, H. E. 1987, Computer Graphics 21(4), 163" },
    { N_("Resonancias de movimientos medios"),
      N_("Ángulo crítico σ = u λ − w λ′ − (u − w) ϖ para P/P′ ≈ u/w, en a ≈ a′ (u/w)<sup>2/3</sup>. Se busca libración en "
         "ventanas de la integración: si σ deja libre un arco de al menos 100°, libra alrededor del centro de los valores."),
      "Murray, C. D. & Dermott, S. F. 1999, Solar System Dynamics, ch. 8\n"
      "Orbit Lab (Sculptor Astro Soft), engine/Resonance.kt" },
    { N_("Fondo del cinturón y familias"),
      N_("Densidad de todos los asteroides del MPC (elementos osculadores) y, de los elementos propios de AstDyS, las "
         "familias principales y los asteroides en las resonancias seculares ν6, ν5 y ν16. Curvas T<sub>J</sub> = 3 y 2, "
         "q = a<sub>J</sub>, Q = a<sub>J</sub> y el límite NEO q = 1.3 ua."),
      "Knežević, Z. & Milani, A. 2003, A&A 403, 1165\n"
      "Nesvorný, D., Brož, M. & Carruba, V. 2015, in Asteroids IV, Univ. Arizona Press, 297" },
    { N_("Encuentro alrededor del planeta"),
      N_("La cónica de dos cuerpos relativa al planeta por el punto más cercano: v∞ = √(v² − 2Gm/r) y desviación "
         "2 arcsen(1/e)."),
      "Öpik, E. J. 1976, Interplanetary Encounters, Elsevier" },
};

static const Ref DATA[] = {
    { N_("Órbitas y covarianzas"),
      N_("Small-Body Database del JPL (elementos, covarianza y parámetros no gravitacionales) y Horizons."),
      "JPL Solar System Dynamics: ssd-api.jpl.nasa.gov (sbdb.api, horizons.api)" },
    { N_("Catálogo por familias"),
      N_("Una selección de MPCORB.DAT y CometEls.txt del Minor Planet Center, la misma de Orbit Lab (data/catalog/)."),
      "Minor Planet Center, minorplanetcenter.net\nAstDyS-2, newton.spacedys.com/astdys2" },
};

static const Ref NEXT[] = {
    { N_("Wisdom–Holman"),
      N_("Simpléctico de paso fijo: alterna el movimiento kepleriano alrededor del Sol con los empujones de los planetas. "
         "Muy rápido para 10⁵–10⁶ años mientras no haya encuentros cercanos."),
      "Wisdom, J. & Holman, M. 1991, AJ 102, 1528\n"
      "Rein, H. & Tamayo, D. 2015, MNRAS 452, 376" },
    { N_("Híbrido simpléctico (Mercury)"),
      N_("Wisdom–Holman lejos de los planetas y un integrador preciso dentro de unos radios de Hill, con una función de "
         "cambio suave entre los dos. Resuelve los encuentros sin perder la velocidad."),
      "Chambers, J. E. 1999, MNRAS 304, 793\n"
      "Rein, H. et al. 2019, MNRAS 485, 5490" },
    { N_("Otros de la misma familia"),
      N_("RMVS3 de SWIFT (encuentros con subpasos), EVORB (segundo orden y Bulirsch–Stoer en los encuentros) y SyMBA."),
      "Levison, H. F. & Duncan, M. J. 1994, Icarus 108, 18\n"
      "Fernández, J. A., Gallardo, T. & Brunini, A. 2002, Icarus 159, 358\n"
      "Duncan, M. J., Levison, H. F. & Lee, M. H. 1998, AJ 116, 2067" },
};

#define SEC(n, a) { n, a, (int)(sizeof a / sizeof a[0]) }
static const Section SECTIONS[] = {
    SEC(N_("Qué integrador usar"), CHOOSE), SEC(N_("Integración"), INTEGRATION), SEC(N_("Fuerzas"), FORCES), SEC(N_("Efemérides y constantes"), EPHEM),
    SEC(N_("Órbitas y clones"), ORBITS), SEC(N_("Vistas"), VIEWS), SEC(N_("Datos"), DATA),
    SEC(N_("En camino (0.2): los integradores simplécticos"), NEXT),
};

static GtkWidget *label(const char *markup)
{
    GtkWidget *l = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(l), markup);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_selectable(GTK_LABEL(l), TRUE);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0);
    gtk_widget_set_size_request(l, 600, -1);
    gtk_widget_set_can_focus(l, FALSE);
    return l;
}

/* Todo como texto, para copiarlo (lo que se pega en un informe). */
static GString *as_text(void)
{
    GString *s = g_string_new("Mechanica — ");
    g_string_append_printf(s, "%s\n", _("Referencias"));
    for (size_t k = 0; k < G_N_ELEMENTS(SECTIONS); k++) {
        g_string_append_printf(s, "\n%s\n", _(SECTIONS[k].name));
        for (int q = 0; q < SECTIONS[k].n; q++) {
            const Ref *r = &SECTIONS[k].r[q];
            char *plain = NULL;
            pango_parse_markup(_(r->body), -1, 0, NULL, &plain, NULL, NULL);
            g_string_append_printf(s, "\n  %s. %s\n", _(r->title), plain ? plain : "");
            g_free(plain);
            if (r->refs[0]) {
                char **lines = g_strsplit(r->refs, "\n", -1);
                for (int j = 0; lines[j]; j++) g_string_append_printf(s, "    — %s\n", lines[j]);
                g_strfreev(lines);
            }
        }
    }
    return s;
}

void mc_refs_dialog(App *a)
{
    GtkWidget *dlg = gtk_dialog_new_with_buttons(_("Referencias: algoritmos, fórmulas y trabajos"), GTK_WINDOW(a->win),
                                                 GTK_DIALOG_MODAL, _("Copiar todo"), 1, GTK_STOCK_CLOSE, GTK_RESPONSE_CLOSE,
                                                 NULL);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 700, 620);
    GtkWidget *box = gtk_vbox_new(FALSE, 4);
    gtk_container_set_border_width(GTK_CONTAINER(box), 10);
    char *intro = g_markup_printf_escaped("<i>%s</i>",
        _("Todo lo que Mechanica calcula sale de estos trabajos. Los algoritmos están escritos desde los artículos, sin "
          "copiar código de otros programas; REBOUND, SWIFT y Mercury sirven para comparar resultados."));
    gtk_box_pack_start(GTK_BOX(box), label(intro), FALSE, FALSE, 4);
    g_free(intro);
    for (size_t k = 0; k < G_N_ELEMENTS(SECTIONS); k++) {
        char *h = g_markup_printf_escaped("<span size='large' weight='bold' foreground='#A07820'>%s</span>", _(SECTIONS[k].name));
        gtk_box_pack_start(GTK_BOX(box), label(h), FALSE, FALSE, 8);
        g_free(h);
        for (int q = 0; q < SECTIONS[k].n; q++) {
            const Ref *r = &SECTIONS[k].r[q];
            char *t = g_markup_printf_escaped("<b>%s</b>", _(r->title));
            GString *m = g_string_new(t);
            g_free(t);
            g_string_append_printf(m, "\n%s", _(r->body));
            if (r->refs[0]) {
                char *e = g_markup_escape_text(r->refs, -1);
                g_string_append_printf(m, "\n<small><span foreground='#555'>%s</span></small>", e);
                g_free(e);
            }
            gtk_box_pack_start(GTK_BOX(box), label(m->str), FALSE, FALSE, 3);
            g_string_free(m, TRUE);
        }
    }
    GtkWidget *sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_add_with_viewport(GTK_SCROLLED_WINDOW(sc), box);
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dlg))), sc, TRUE, TRUE, 0);
    gtk_widget_show_all(dlg);
    while (gtk_dialog_run(GTK_DIALOG(dlg)) == 1) {
        GString *s = as_text();
        gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), s->str, (gint)s->len);
        g_string_free(s, TRUE);
        app_status(a, "%s", _("Referencias copiadas al portapapeles"));
    }
    gtk_widget_destroy(dlg);
}
