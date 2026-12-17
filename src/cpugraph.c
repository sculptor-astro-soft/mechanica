/* Mechanica — la actividad del procesador en el último minuto (una muestra por segundo): el uso total como área y,
 * a la derecha, una barra por núcleo. En Linux sale de /proc/stat; en FreeBSD y DragonFly, de sysctl kern.cp_times
 * (por núcleo); en NetBSD y OpenBSD, de kern.cp_time (solo el total); en Windows, de GetSystemTimes (solo el total).
 * Donde no hay cómo leerlo, queda vacía.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "app.h"
#include "draw.h"
#include "i18n.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#elif defined(__FreeBSD__) || defined(__DragonFly__)
#include <sys/types.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#elif defined(__NetBSD__) || defined(__OpenBSD__)
#include <sys/param.h>
#include <sys/sched.h>
#include <sys/sysctl.h>
#endif

#define HIST 60
#define MAXCPU 64

typedef struct {
    GtkWidget *area;
    unsigned long long busy[MAXCPU + 1], total[MAXCPU + 1];
    float hist[HIST], core[MAXCPU];
    int n, ncpu, have;
} Cpu;

#ifdef _WIN32
/* Windows: el uso total con GetSystemTimes, en el slot 0 y como si fuera un solo núcleo (por núcleo haría
 * falta una función no documentada). */
static int read_stat(unsigned long long *busy, unsigned long long *total)
{
    FILETIME fi, fk, fu;
    if (!GetSystemTimes(&fi, &fk, &fu)) return -1;
    unsigned long long idle = ((unsigned long long)fi.dwHighDateTime << 32) | fi.dwLowDateTime;
    unsigned long long kern = ((unsigned long long)fk.dwHighDateTime << 32) | fk.dwLowDateTime;   /* con lo ocioso */
    unsigned long long user = ((unsigned long long)fu.dwHighDateTime << 32) | fu.dwLowDateTime;
    total[0] = total[1] = kern + user;
    busy[0] = busy[1] = kern + user - idle;
    return 1;
}
#elif defined(__FreeBSD__) || defined(__DragonFly__)
/* FreeBSD: kern.cp_times da CPUSTATES contadores (usuario, nice, sistema, interrupciones, ocioso) por núcleo; el
 * total (slot 0) es la suma. */
static int read_stat(unsigned long long *busy, unsigned long long *total)
{
    long t[(MAXCPU + 1) * CPUSTATES];
    size_t len = sizeof t;
    if (sysctlbyname("kern.cp_times", t, &len, NULL, 0) != 0 || len < CPUSTATES * sizeof(long)) return -1;
    int n = (int)(len / (CPUSTATES * sizeof(long)));
    if (n > MAXCPU) n = MAXCPU;
    total[0] = busy[0] = 0;
    for (int c = 0; c < n; c++) {
        unsigned long long tot = 0;
        for (int k = 0; k < CPUSTATES; k++) tot += (unsigned long long)t[c * CPUSTATES + k];
        total[c + 1] = tot;
        busy[c + 1] = tot - (unsigned long long)t[c * CPUSTATES + CP_IDLE];
        total[0] += total[c + 1];
        busy[0] += busy[c + 1];
    }
    return n;
}
#elif defined(__NetBSD__) || defined(__OpenBSD__)
/* NetBSD y OpenBSD: kern.cp_time da el total de todos los núcleos (como en Windows, sin barras por núcleo). */
static int read_stat(unsigned long long *busy, unsigned long long *total)
{
    unsigned long long tot = 0, idle;
#ifdef __NetBSD__
    uint64_t t[CPUSTATES];
    size_t len = sizeof t;
    if (sysctlbyname("kern.cp_time", t, &len, NULL, 0) != 0) return -1;
#else
    long t[CPUSTATES];
    size_t len = sizeof t;
    int mib[2] = { CTL_KERN, KERN_CPTIME };
    if (sysctl(mib, 2, t, &len, NULL, 0) != 0) return -1;
#endif
    for (int k = 0; k < CPUSTATES; k++) tot += (unsigned long long)t[k];
    idle = (unsigned long long)t[CP_IDLE];
    total[0] = total[1] = tot;
    busy[0] = busy[1] = tot - idle;
    return 1;
}
#else
/* Linux: lee las líneas «cpu» (slot 0) y «cpuN» (slot N + 1); devuelve cuántos núcleos. */
static int read_stat(unsigned long long *busy, unsigned long long *total)
{
    FILE *f = fopen("/proc/stat", "r");
    if (!f) return -1;
    char line[512];
    int n = 0;
    while (fgets(line, sizeof line, f)) {
        if (strncmp(line, "cpu", 3)) break;
        char *s = line + 3;
        int slot = 0;
        if (*s != ' ') { slot = (int)strtol(s, &s, 10) + 1; if (slot > MAXCPU) continue; if (slot > n) n = slot; }
        unsigned long long v[8] = { 0 }, tot = 0;
        for (int k = 0; k < 8; k++) {
            char *e;
            v[k] = strtoull(s, &e, 10);
            if (e == s) break;
            s = e;
            tot += v[k];
        }
        busy[slot] = tot - v[3] - v[4];
        total[slot] = tot;
    }
    fclose(f);
    return n;
}
#endif

static gboolean tick(gpointer data)
{
    Cpu *c = data;
    unsigned long long b[MAXCPU + 1], t[MAXCPU + 1];
    int n = read_stat(b, t);
    if (n < 0) return TRUE;
    if (c->have) {
        double db = (double)(b[0] - c->busy[0]), dt = (double)(t[0] - c->total[0]);
        memmove(c->hist, c->hist + 1, sizeof(float) * (HIST - 1));
        c->hist[HIST - 1] = dt > 0 ? (float)(db / dt) : 0;
        if (c->n < HIST) c->n++;
        for (int k = 1; k <= n && k <= MAXCPU; k++) {
            double d2 = (double)(t[k] - c->total[k]);
            c->core[k - 1] = d2 > 0 ? (float)((double)(b[k] - c->busy[k]) / d2) : 0;
        }
    }
    c->ncpu = n < MAXCPU ? n : MAXCPU;
    memcpy(c->busy, b, sizeof b);
    memcpy(c->total, t, sizeof t);
    c->have = 1;
    if (gtk_widget_get_mapped(c->area)) gtk_widget_queue_draw(c->area);
    return TRUE;
}

static gboolean on_expose(GtkWidget *w, GdkEventExpose *ev, Cpu *c)
{
    (void)ev;
    GtkAllocation al;
    gtk_widget_get_allocation(w, &al);
    double W = al.width, H = al.height;
    cairo_t *cr = gdk_cairo_create(gtk_widget_get_window(w));
    dr_rgb(cr, DR_BG, 1);
    cairo_paint(cr);
    double bars = c->ncpu > 0 ? fmin(W * 0.3, c->ncpu * 5.0 + 6) : 0, gw = W - bars - 4;
    /* la grilla: 25, 50 y 75 % */
    dr_rgb(cr, DR_GRID, 1);
    cairo_set_line_width(cr, 1);
    for (int q = 1; q < 4; q++) { cairo_move_to(cr, 0, floor(H * q / 4) + 0.5); cairo_line_to(cr, gw, floor(H * q / 4) + 0.5); }
    cairo_stroke(cr);
    /* el uso total */
    if (c->n > 1) {
        double dx = gw / (HIST - 1);
        int k0 = HIST - c->n;
        cairo_move_to(cr, k0 * dx, H);
        for (int k = k0; k < HIST; k++) cairo_line_to(cr, k * dx, H - c->hist[k] * (H - 2) - 1);
        cairo_line_to(cr, gw, H);
        cairo_close_path(cr);
        dr_rgb(cr, DR_CYAN, 0.3);
        cairo_fill_preserve(cr);
        cairo_new_path(cr);
        for (int k = k0; k < HIST; k++) cairo_line_to(cr, k * dx, H - c->hist[k] * (H - 2) - 1);
        dr_rgb(cr, DR_CYAN, 1);
        cairo_set_line_width(cr, 1.4);
        cairo_stroke(cr);
    }
    /* una barra por núcleo */
    if (c->ncpu > 0) {
        double bw = (bars - 6) / c->ncpu, x0 = W - bars + 4;
        for (int k = 0; k < c->ncpu; k++) {
            dr_rgb(cr, DR_GRID, 1);
            cairo_rectangle(cr, x0 + k * bw, 0, fmax(1, bw - 1), H);
            cairo_fill(cr);
            dr_rgb(cr, DR_GOLD, 1);
            cairo_rectangle(cr, x0 + k * bw, H - c->core[k] * H, fmax(1, bw - 1), c->core[k] * H);
            cairo_fill(cr);
        }
    }
    char s[32];
    snprintf(s, sizeof s, "%.0f %%", c->n ? 100 * c->hist[HIST - 1] : 0.0);
    dr_rgb(cr, DR_INK, 0.95);
    dr_text(cr, "Sans 8", s, 4, 12, 0);
    cairo_destroy(cr);
    return TRUE;
}

GtkWidget *cpugraph_new(void)
{
    Cpu *c = g_new0(Cpu, 1);
    c->area = gtk_drawing_area_new();
    gtk_widget_set_size_request(c->area, -1, 46);
    gtk_widget_set_tooltip_text(c->area, _("Uso del procesador en el último minuto (todo el sistema) y, a la derecha, cada núcleo"));
    g_signal_connect(c->area, "expose-event", G_CALLBACK(on_expose), c);
    tick(c);
    g_timeout_add_seconds(1, tick, c);
    return c->area;
}
