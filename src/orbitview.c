/* Mechanica — Órbitas: las órbitas en una muestra de la corrida (los planetas, el objeto grueso y sus clones finos,
 * con la flecha al perihelio). Se arrastra para girar la vista en tiempo real, la rueda acerca, el deslizador y
 * «▶» recorren la corrida; en 2 cuerpos la animación da la vuelta al período una y otra vez. Portado de Orbit Lab
 * (OrbitView.kt).
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "plot.h"
#include "draw.h"
#include "i18n.h"
#include "../core/kepler.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static void rotate(double px, double py, double i, double node, double peri, double out[3])
{
    double cO = cos(node), sO = sin(node), cw = cos(peri), sw = sin(peri), ci = cos(i), si = sin(i);
    out[0] = (cO * cw - sO * sw * ci) * px + (-cO * sw - sO * cw * ci) * py;
    out[1] = (sO * cw + cO * sw * ci) * px + (-sO * sw + cO * cw * ci) * py;
    out[2] = (sw * si) * px + (cw * si) * py;
}

int orbit_points(double a, double e, double i, double node, double peri, double r_max, int n, double (*out)[3])
{
    int m = 0;
    if (e < 1) {
        double b = a * sqrt(1 - e * e);
        for (int k = 0; k <= n; k++) { double E = 2 * MC_PI * k / n; rotate(a * (cos(E) - e), b * sin(E), i, node, peri, out[m++]); }
    } else {
        double q = a * (1 - e), p = q * (1 + e), numax = acos(-1 / e) * 0.999;
        for (int k = 0; k <= n; k++) {
            double nu = -numax + 2 * numax * k / n, r = p / (1 + e * cos(nu));
            if (r > r_max) continue;
            rotate(r * cos(nu), r * sin(nu), i, node, peri, out[m++]);
        }
    }
    return m;
}

void orbit_position(double a, double e, double i, double node, double peri, double m, double out[3])
{
    double s[6];
    mc_state_from_elements(MC_GM_SUN, a, e, i, node, peri, m, s);
    out[0] = s[0]; out[1] = s[1]; out[2] = s[2];
}

/* La vista ortográfica: yaw alrededor del polo de la eclíptica, pitch alrededor de la horizontal (0 = desde arriba). */
typedef struct { double yaw, pitch, scale, cx, cy; } View;

static double vx(const View *v, const double p[3]) { return v->cx + (p[0] * cos(v->yaw) - p[1] * sin(v->yaw)) * v->scale; }
static double vy(const View *v, const double p[3])
{
    double y1 = p[0] * sin(v->yaw) + p[1] * cos(v->yaw);
    return v->cy - (y1 * cos(v->pitch) - p[2] * sin(v->pitch)) * v->scale;
}

static void poly(cairo_t *cr, const View *v, double (*pts)[3], int n)
{
    if (n < 2) return;
    cairo_move_to(cr, vx(v, pts[0]), vy(v, pts[0]));
    for (int k = 1; k < n; k++) cairo_line_to(cr, vx(v, pts[k]), vy(v, pts[k]));
    cairo_stroke(cr);
}

/* U+FE0E pide el glifo de texto y no el emoji en color (♈ es emoji por omisión en Linux). El Pango de GTK 2 para
 * Windows no lo conoce y dibuja una caja con el código; allá no hay emoji en color, así que no hace falta. */
#ifdef _WIN32
#define TXT ""
#else
#define TXT "\uFE0E"
#endif

static const char *planet_symbol(McBodyId b)
{
    switch (b) {
    case MC_MERCURY: return "☿" TXT;
    case MC_VENUS: return "♀" TXT;
    case MC_EARTH: case MC_EMB: return "⊕" TXT;
    case MC_MOON: return "☾" TXT;
    case MC_MARS: return "♂" TXT;
    case MC_JUPITER: return "♃" TXT;
    case MC_SATURN: return "♄" TXT;
    case MC_URANUS: return "♅" TXT;
    case MC_NEPTUNE: return "♆" TXT;
    default: return "☉" TXT;
    }
}

static double nice_len(double x)
{
    if (!(x > 0)) return 1;
    double p = pow(10, floor(log10(x))), m = x / p;
    return p * (m < 2 ? 1 : m < 5 ? 2 : 5);
}

static int loops(const Views *v) { return v->run && v->run->problem == MC_PROBLEM_TWO; }

/* La muestra que vale en el tiempo t (la última antes de t en el sentido de la integración) y cuánto pasó desde ella. */
static int sample_at(const RunData *r, double t, double *dt)
{
    int n = r->ns;
    if (n < 2) { *dt = t - r->jd[0]; return 0; }
    double f = (t - r->jd[0]) / (r->jd[n - 1] - r->jd[0]) * (n - 1);
    int k = (int)floor(f + 1e-9);
    if (k < 0) k = 0;
    if (k > n - 1) k = n - 1;
    *dt = t - r->jd[k];
    return k;
}

/* El último tiempo con datos de alguna partícula (una integración detenida termina antes). */
static double data_end(const RunData *r)
{
    int m = 1;
    for (int q = 0; q < r->np; q++) if (r->p[q].n > m) m = r->p[q].n;
    if (m > r->ns) m = r->ns;
    return r->jd[m - 1];
}

/* La anomalía media llevada de la muestra al tiempo t por el movimiento kepleriano (entre muestras). */
static double mean_at(double a, double m, double dt) { return m + sqrt(MC_GM_SUN / fabs(a * a * a)) * dt; }

static const char *fate_text(const char *f)
{
    if (!strcmp(f, "planet")) return _("chocó con un planeta");
    if (!strcmp(f, "sun")) return _("cayó al Sol");
    if (!strcmp(f, "ejected")) return _("eyectado");
    return _("fin de los datos");
}

static gboolean on_orbit_expose(GtkWidget *w, GdkEventExpose *ev, Views *v)
{
    (void)ev;
    GtkAllocation al;
    gtk_widget_get_allocation(w, &al);
    double W = al.width, H = al.height;
    cairo_t *cr = gdk_cairo_create(gtk_widget_get_window(w));
    dr_rgb(cr, DR_BG, 1);
    cairo_paint(cr);
    const RunData *r = v->run;
    if (!r || !r->np || isnan(r->jd[0])) {
        dr_rgb(cr, DR_INK, 0.8);
        dr_text(cr, "Sans 10.5", r ? _("Esta integración todavía no tiene muestras.") : _("Elegí una integración en «Integraciones»."), W / 2, 60, 1);
        cairo_destroy(cr);
        return TRUE;
    }
    double dt, t = v->orb_t;
    int k = sample_at(r, t, &dt);
    /* la extensión: los afelios de las órbitas nominales (y el planeta resaltado) */
    double ext = 1.2;
    for (int q = 0; q < r->np; q++) {
        const RdParticle *p = &r->p[q];
        int kk = k < p->n ? k : p->n - 1;
        if (p->clone || (v->orb_only >= 0 && p->object != v->orb_only) || kk < 0 || isnan(p->a[kk])) continue;
        double a = p->a[kk], e = p->e[kk];
        ext = fmax(ext, e < 1 ? a * (1 + e) : 3 * a * (1 - e));
    }
    int hp = v->orb_highlight < MC_NBODIES ? rd_planet(r, v->orb_highlight) : -1;
    if (hp >= 0 && !isnan(r->pl[hp].a[k])) ext = fmax(ext, r->pl[hp].a[k] * 1.3);
    ext = fmin(ext, 80.0) * 1.08;
    View vw = { v->yaw, v->pitch, fmin(W, H) / 2 / ext * v->zoom, W / 2, H / 2 };
    static double pts[401][3];
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    /* la eclíptica de referencia: el eje x (hacia el equinoccio), tenue */
    double o[3] = { 0, 0, 0 }, xe[3] = { ext * 0.9 / v->zoom, 0, 0 };
    dr_rgb(cr, DR_GRID, 0.9);
    cairo_set_line_width(cr, 1);
    double dash[2] = { 3, 4 };
    cairo_set_dash(cr, dash, 2, 0);
    cairo_move_to(cr, vx(&vw, o), vy(&vw, o));
    cairo_line_to(cr, vx(&vw, xe), vy(&vw, xe));
    cairo_stroke(cr);
    cairo_set_dash(cr, NULL, 0, 0);
    dr_rgb(cr, DR_DIM, 0.9);
    dr_text(cr, "Sans 8", "♈" TXT, vx(&vw, xe) + 4, vy(&vw, xe) + 4, 0);
    /* los planetas de la integración */
    for (int q = 0; q < r->npl; q++) {
        const RdPlanet *pl = &r->pl[q];
        if (pl->body == MC_MOON) continue;
        double a = pl->a[k];
        if (isnan(a) || a > ext * 1.4 / v->zoom) continue;
        double e = isnan(pl->e[k]) ? 0 : pl->e[k], i = isnan(pl->i[k]) ? 0 : pl->i[k];
        double node = isnan(pl->node[k]) ? 0 : pl->node[k], peri = isnan(pl->peri[k]) ? 0 : pl->peri[k];
        int hl = pl->body == v->orb_highlight || (v->orb_highlight == MC_EARTH && pl->body == MC_EMB);
        dr_rgb(cr, hl ? DR_GOLD : DR_BLUE, hl ? 1 : 0.55);
        cairo_set_line_width(cr, hl ? 2 : 1);
        poly(cr, &vw, pts, orbit_points(a, e, i, node, peri, ext * 2, 200, pts));
        double pos[3];
        orbit_position(a, e, i, node, peri, mean_at(a, pl->lambda[k] - node - peri, dt), pos);
        dr_rgb(cr, hl ? DR_GOLD : DR_INK, 1);
        cairo_arc(cr, vx(&vw, pos), vy(&vw, pos), 3.5, 0, 2 * MC_PI);
        cairo_fill(cr);
        dr_text(cr, "Sans 10", planet_symbol(pl->body), vx(&vw, pos) + 5, vy(&vw, pos) - 4, 0);
    }
    /* los clones, después las órbitas nominales con la flecha al perihelio */
    for (int pass = 0; pass < 2; pass++)
        for (int q = 0; q < r->np; q++) {
            const RdParticle *p = &r->p[q];
            if ((p->clone == 0) != pass) continue;
            if (v->orb_only >= 0 && p->object != v->orb_only) continue;
            if (p->n < 1) continue;
            if (k >= p->n) {
                /* terminó antes: una cruz donde quedó, y por qué */
                int kl = p->n - 1;
                if (isnan(p->a[kl])) continue;
                double pos[3];
                orbit_position(p->a[kl], p->e[kl], p->i[kl], p->node[kl], p->peri[kl], p->m[kl], pos);
                double X = vx(&vw, pos), Y = vy(&vw, pos);
                dr_object(cr, p->object, pass ? 0.9 : 0.4);
                cairo_set_line_width(cr, pass ? 2 : 1);
                cairo_move_to(cr, X - 5, Y - 5); cairo_line_to(cr, X + 5, Y + 5);
                cairo_move_to(cr, X - 5, Y + 5); cairo_line_to(cr, X + 5, Y - 5);
                cairo_stroke(cr);
                if (pass) {
                    char d[32], *m;
                    rd_date(r->jd[kl], d, sizeof d);
                    m = g_strdup_printf("%s · %s %s", r->names[p->object], fate_text(p->fate), d);
                    char *e = g_markup_escape_text(m, -1);
                    dr_text(cr, "Sans 9", e, X + 8, Y - 6, 0);
                    g_free(e); g_free(m);
                }
                continue;
            }
            if (isnan(p->a[k])) continue;
            double a = p->a[k], e = p->e[k], i = p->i[k], node = p->node[k], peri = p->peri[k];
            double m = mean_at(a, p->m[k], dt);
            dr_object(cr, p->object, pass ? 1 : 0.31);
            cairo_set_line_width(cr, pass ? 2.2 : 0.8);
            poly(cr, &vw, pts, orbit_points(a, e, i, node, peri, ext * 2, pass ? 360 : 90, pts));
            double pos[3];
            orbit_position(a, e, i, node, peri, m, pos);
            dr_object(cr, p->object, pass ? 1 : 0.63);
            cairo_arc(cr, vx(&vw, pos), vy(&vw, pos), pass ? 4.5 : 2.2, 0, 2 * MC_PI);
            cairo_fill(cr);
            if (pass) {
                double qv[3];
                rotate(a * (1 - e), 0, i, node, peri, qv);
                double sx = vx(&vw, o), sy = vy(&vw, o), qx = vx(&vw, qv), qy = vy(&vw, qv);
                dr_object(cr, p->object, 1);
                cairo_set_line_width(cr, 1.6);
                cairo_move_to(cr, sx, sy);
                cairo_line_to(cr, qx, qy);
                double ang = atan2(qy - sy, qx - sx);
                for (int s = -1; s <= 1; s += 2) {
                    cairo_move_to(cr, qx, qy);
                    cairo_line_to(cr, qx + 8 * cos(ang + s * 2.6), qy + 8 * sin(ang + s * 2.6));
                }
                cairo_stroke(cr);
                if (r->nobj > 1) dr_text(cr, "Sans Bold 9", r->names[p->object], vx(&vw, pos) + 7, vy(&vw, pos) - 6, 0);
            }
        }
    /* el Sol */
    dr_rgb(cr, DR_GOLD, 1);
    cairo_arc(cr, vx(&vw, o), vy(&vw, o), 5, 0, 2 * MC_PI);
    cairo_fill(cr);
    /* la fecha, el día dentro del período (2 cuerpos), la escala */
    char buf[128], date[32];
    rd_date(t, date, sizeof date);
    if (loops(v)) snprintf(buf, sizeof buf, "%s   (%s %.0f / %.0f)", date, _("día"), t - r->jd[0], r->jd[r->ns - 1] - r->jd[0]);
    else snprintf(buf, sizeof buf, "%s", date);
    dr_rgb(cr, DR_INK, 1);
    dr_text(cr, "Sans 10", buf, 10, 20, 0);
    double bar = nice_len(ext / v->zoom / 2), px = bar * vw.scale;
    cairo_set_line_width(cr, 1.2);
    cairo_move_to(cr, 10, H - 12);
    cairo_line_to(cr, 10 + px, H - 12);
    cairo_stroke(cr);
    snprintf(buf, sizeof buf, bar >= 1 ? "%.0f ua" : "%.2g ua", bar);
    dr_text(cr, "Sans 9", buf, 16 + px, H - 8, 0);
    dr_rgb(cr, DR_DIM, 1);
    dr_text(cr, "Sans 8.5", _("Arrastrá para girar · rueda: zoom · doble clic: desde arriba"), W - 10, H - 8, 2);
    cairo_destroy(cr);
    return TRUE;
}

#define SCALE_N 2000.0

static void update_speed_label(Views *v)
{
    double dps = v->orb_speed * 25;   /* 25 cuadros por segundo */
    char *t;
    if (fabs(dps) >= 2 * MC_YEAR_D) t = g_strdup_printf(_("%.3g años/s"), fabs(dps) / MC_YEAR_D);
    else t = g_strdup_printf(_("%.3g días/s"), fabs(dps));
    gtk_label_set_text(GTK_LABEL(v->orb_speed_label), t);
    g_free(t);
}

static void set_t(Views *v, double t)
{
    if (!v->run) return;
    double lo = fmin(v->orb_t0, v->orb_t1), hi = fmax(v->orb_t0, v->orb_t1);
    if (t < lo) t = lo;
    if (t > hi) t = hi;
    v->orb_t = t;
    v->orb_setting = 1;
    gtk_range_set_value(GTK_RANGE(v->orb_scale), v->orb_t1 != v->orb_t0 ? (t - v->orb_t0) / (v->orb_t1 - v->orb_t0) * SCALE_N : 0);
    v->orb_setting = 0;
    gtk_widget_queue_draw(v->orb_area);
}

static gboolean on_tick(gpointer data)
{
    Views *v = data;
    if (!v->run || !v->orb_playing) { v->orb_timer = 0; return FALSE; }
    double sgn = v->orb_t1 >= v->orb_t0 ? 1 : -1, t = v->orb_t + sgn * v->orb_speed;
    if ((t - v->orb_t1) * sgn > 0) {
        if (loops(v)) t = v->orb_t0 + (t - v->orb_t1);
        else {
            set_t(v, v->orb_t1);
            orbitview_stop(v);
            return FALSE;
        }
    }
    set_t(v, t);
    return TRUE;
}

static void play(Views *v, int on)
{
    v->orb_playing = on;
    gtk_button_set_label(GTK_BUTTON(v->orb_play), on ? "❚❚" : "▶");
    if (on && !v->orb_timer) {
        if (v->run && fabs(v->orb_t - v->orb_t1) < 1e-9) set_t(v, v->orb_t0);
        v->orb_timer = g_timeout_add(40, on_tick, v);
    }
}

void orbitview_stop(Views *v)
{
    v->orb_playing = 0;
    if (v->orb_timer) { g_source_remove(v->orb_timer); v->orb_timer = 0; }
    if (v->orb_play) gtk_button_set_label(GTK_BUTTON(v->orb_play), "▶");
}

static void on_play(GtkButton *b, Views *v) { (void)b; play(v, !v->orb_playing); }

static void on_scale(GtkRange *rg, Views *v)
{
    if (v->orb_setting || !v->run) return;
    v->orb_t = v->orb_t0 + gtk_range_get_value(rg) / SCALE_N * (v->orb_t1 - v->orb_t0);
    gtk_widget_queue_draw(v->orb_area);
}

static gboolean on_scale_press(GtkWidget *w, GdkEventButton *e, Views *v) { (void)w; (void)e; orbitview_stop(v); return FALSE; }

static void on_slower(GtkButton *b, Views *v) { (void)b; v->orb_speed /= 2; update_speed_label(v); }
static void on_faster(GtkButton *b, Views *v) { (void)b; v->orb_speed *= 2; update_speed_label(v); }

static void reset_view(Views *v) { v->yaw = 0; v->pitch = 0; v->zoom = 1; gtk_widget_queue_draw(v->orb_area); }

static gboolean on_press(GtkWidget *w, GdkEventButton *e, Views *v)
{
    (void)w;
    if (e->type == GDK_2BUTTON_PRESS) { reset_view(v); return TRUE; }
    if (e->button == 1) { v->orb_drag = 1; v->rx = e->x; v->ry = e->y; }
    return TRUE;
}

static gboolean on_release(GtkWidget *w, GdkEventButton *e, Views *v) { (void)w; (void)e; v->orb_drag = 0; return TRUE; }

static gboolean on_motion(GtkWidget *w, GdkEventMotion *e, Views *v)
{
    if (!v->orb_drag) return FALSE;
    GtkAllocation al;
    gtk_widget_get_allocation(w, &al);
    v->yaw += (e->x - v->rx) / al.width * 3;
    v->pitch += (e->y - v->ry) / al.height * 3;
    if (v->pitch > 1.6) v->pitch = 1.6;
    if (v->pitch < -1.6) v->pitch = -1.6;
    v->rx = e->x; v->ry = e->y;
    gtk_widget_queue_draw(w);
    return TRUE;
}

static gboolean on_scroll(GtkWidget *w, GdkEventScroll *e, Views *v)
{
    if (e->direction == GDK_SCROLL_UP) v->zoom = fmin(400, v->zoom * 1.25);
    else if (e->direction == GDK_SCROLL_DOWN) v->zoom = fmax(0.05, v->zoom / 1.25);
    gtk_widget_queue_draw(w);
    return TRUE;
}

static void on_top(GtkButton *b, Views *v) { (void)b; reset_view(v); }
static void on_side(GtkButton *b, Views *v) { (void)b; v->pitch = 1.5707; gtk_widget_queue_draw(v->orb_area); }

static void on_obj(GtkComboBox *c, Views *v)
{
    v->orb_only = gtk_combo_box_get_active(c) - 1;
    gtk_widget_queue_draw(v->orb_area);
}

static GtkWidget *small_button(const char *label, const char *tip)
{
    GtkWidget *b = gtk_button_new_with_label(label);
    gtk_widget_set_can_focus(b, FALSE);
    if (tip) gtk_widget_set_tooltip_text(b, tip);
    return b;
}

GtkWidget *orbitview_build(Views *v)
{
    GtkWidget *box = gtk_vbox_new(FALSE, 2);
    v->orb_area = gtk_drawing_area_new();
    gtk_widget_add_events(v->orb_area, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK | GDK_SCROLL_MASK);
    g_signal_connect(v->orb_area, "expose-event", G_CALLBACK(on_orbit_expose), v);
    g_signal_connect(v->orb_area, "button-press-event", G_CALLBACK(on_press), v);
    g_signal_connect(v->orb_area, "button-release-event", G_CALLBACK(on_release), v);
    g_signal_connect(v->orb_area, "motion-notify-event", G_CALLBACK(on_motion), v);
    g_signal_connect(v->orb_area, "scroll-event", G_CALLBACK(on_scroll), v);
    gtk_box_pack_start(GTK_BOX(box), v->orb_area, TRUE, TRUE, 0);
    GtkWidget *bar = gtk_hbox_new(FALSE, 4);
    gtk_container_set_border_width(GTK_CONTAINER(bar), 3);
    v->orb_play = small_button("▶", _("Reproducir o pausar"));
    g_signal_connect(v->orb_play, "clicked", G_CALLBACK(on_play), v);
    GtkWidget *slower = small_button("«", _("Más lento"));
    GtkWidget *faster = small_button("»", _("Más rápido"));
    g_signal_connect(slower, "clicked", G_CALLBACK(on_slower), v);
    g_signal_connect(faster, "clicked", G_CALLBACK(on_faster), v);
    v->orb_speed_label = gtk_label_new("");
    gtk_label_set_width_chars(GTK_LABEL(v->orb_speed_label), 11);
    v->orb_scale = gtk_hscale_new_with_range(0, SCALE_N, 1);
    gtk_scale_set_draw_value(GTK_SCALE(v->orb_scale), FALSE);
    gtk_widget_set_can_focus(v->orb_scale, FALSE);
    g_signal_connect(v->orb_scale, "value-changed", G_CALLBACK(on_scale), v);
    g_signal_connect(v->orb_scale, "button-press-event", G_CALLBACK(on_scale_press), v);
    GtkWidget *top = small_button(_("Desde arriba"), _("La eclíptica de frente, x hacia el equinoccio"));
    g_signal_connect(top, "clicked", G_CALLBACK(on_top), v);
    GtkWidget *side = small_button(_("De canto"), _("La eclíptica de canto"));
    g_signal_connect(side, "clicked", G_CALLBACK(on_side), v);
    v->orb_obj = gtk_combo_box_new_text();
    gtk_widget_set_can_focus(v->orb_obj, FALSE);
    g_signal_connect(v->orb_obj, "changed", G_CALLBACK(on_obj), v);
    gtk_box_pack_start(GTK_BOX(bar), v->orb_play, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), slower, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), v->orb_speed_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), faster, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), v->orb_scale, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bar), v->orb_obj, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), top, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(bar), side, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), bar, FALSE, FALSE, 0);
    v->zoom = 1;
    v->orb_only = -1;
    v->orb_highlight = MC_NBODIES;
    return box;
}

/* La velocidad de partida: una vuelta del objeto de período más corto en unos 4 s (en 2 cuerpos, la vuelta en 8 s). */
static double default_speed(const RunData *r)
{
    double span = fabs(r->jd[r->ns - 1] - r->jd[0]);
    if (r->problem == MC_PROBLEM_TWO) return span / 200;
    double pmin = INFINITY;
    for (int q = 0; q < r->np; q++) {
        const RdParticle *p = &r->p[q];
        if (p->clone || !p->n || isnan(p->a[0]) || p->e[0] >= 1) continue;
        pmin = fmin(pmin, mc_period(MC_GM_SUN, p->a[0]));
    }
    double sp = isfinite(pmin) ? pmin / 100 : span / 500;
    return fmax(sp, span / 20000);   /* que la integración entera no lleve más de unos 13 minutos */
}

void orbitview_set_run(Views *v)
{
    orbitview_stop(v);
    const RunData *r = v->run;
    GtkListStore *m = GTK_LIST_STORE(gtk_combo_box_get_model(GTK_COMBO_BOX(v->orb_obj)));
    gtk_list_store_clear(m);
    gtk_combo_box_append_text(GTK_COMBO_BOX(v->orb_obj), _("Todos los objetos"));
    for (int k = 0; r && k < r->nobj; k++) gtk_combo_box_append_text(GTK_COMBO_BOX(v->orb_obj), r->names[k]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(v->orb_obj), 0);
    gtk_widget_set_visible(v->orb_obj, r && r->nobj > 1);
    v->orb_only = -1;
    v->orb_highlight = MC_NBODIES;
    v->yaw = 0; v->pitch = 0; v->zoom = 1;
    if (r && r->np && !isnan(r->jd[0])) {
        v->orb_t0 = r->jd[0];
        v->orb_t1 = data_end(r);
        v->orb_speed = default_speed(r);
    } else { v->orb_t0 = v->orb_t1 = 0; v->orb_speed = 1; }
    update_speed_label(v);
    set_t(v, v->orb_t0);
    gtk_widget_queue_draw(v->orb_area);
    /* dos cuerpos: siempre la misma órbita, así que da vueltas desde el comienzo */
    if (loops(v) && r->np) play(v, 1);
}

void views_orbits_at(Views *v, double jd, McBodyId highlight, int object)
{
    if (!v->run) return;
    orbitview_stop(v);
    v->orb_highlight = highlight;
    gtk_combo_box_set_active(GTK_COMBO_BOX(v->orb_obj), object + 1);
    /* cerca del encuentro: más lento, para verlo pasar */
    v->orb_speed = fmin(v->orb_speed, 0.5);
    update_speed_label(v);
    set_t(v, jd);
}
