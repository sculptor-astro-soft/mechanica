/* Mechanica — el catálogo del MPC por familias y los mapas del cinturón (data/catalog/), hechos por
 * nbody-android/tools/catalog.py y tools/belt.py. Se leen comprimidos con GIO.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "views.h"
#include "settings.h"
#include "i18n.h"

#include <gio/gio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

const char *const CATALOG_CLASSES[12] = { "NEO", "HUN", "MBA", "HIL", "TRO", "CEN", "TNO", "JFC", "ETC", "HTC", "LPC", "HYP" };

int catalog_is_comet(const char *c)
{
    return !strcmp(c, "JFC") || !strcmp(c, "HTC") || !strcmp(c, "LPC") || !strcmp(c, "ETC") || !strcmp(c, "HYP");
}

const char *catalog_class_label(const char *c)
{
    static const char *L[12] = { N_("Cercanos a la Tierra (NEO)"), N_("Hungarias"), N_("Cinturón principal"), N_("Hildas"),
                                 N_("Troyanos de Júpiter"), N_("Centauros"), N_("Transneptunianos"),
                                 N_("Cometas de la familia de Júpiter"), N_("Cometas tipo Encke"), N_("Cometas tipo Halley"),
                                 N_("Cometas de largo período"), N_("Hiperbólicos") };
    for (int k = 0; k < 12; k++) if (!strcmp(c, CATALOG_CLASSES[k])) return _(L[k]);
    return c;
}

/* Todo el archivo .gz en memoria. */
static guint8 *gunzip(const char *name, gsize *len)
{
    char *path = g_build_filename(app_datadir(), "catalog", name, NULL);
    GFile *f = g_file_new_for_path(path);
    g_free(path);
    GInputStream *in = G_INPUT_STREAM(g_file_read(f, NULL, NULL));
    g_object_unref(f);
    if (!in) return NULL;
    GZlibDecompressor *z = g_zlib_decompressor_new(G_ZLIB_COMPRESSOR_FORMAT_GZIP);
    GInputStream *zs = g_converter_input_stream_new(in, G_CONVERTER(z));
    GByteArray *out = g_byte_array_new();
    guint8 buf[65536];
    gssize n;
    while ((n = g_input_stream_read(zs, buf, sizeof buf, NULL, NULL)) > 0) g_byte_array_append(out, buf, (guint)n);
    g_object_unref(zs);
    g_object_unref(z);
    g_object_unref(in);
    *len = out->len;
    return g_byte_array_free(out, FALSE);
}

/* ------------------------------------------------------------------ belt.bin */

static Belt belt;
static int belt_state;   /* 0 sin leer, 1 bien, −1 no está */

static unsigned short u16(const guint8 *p) { return (unsigned short)(p[0] | p[1] << 8); }
static unsigned u32(const guint8 *p) { return (unsigned)p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24; }
static float f32(const guint8 *p) { unsigned u = u32(p); float f; memcpy(&f, &u, 4); return f; }

const Belt *belt_get(void)
{
    if (belt_state) return belt_state > 0 ? &belt : NULL;
    belt_state = -1;
    gsize len;
    guint8 *d = gunzip("belt.bin.gz", &len);
    if (!d || len < 8 || memcmp(d, "NBBG", 4)) { g_free(d); return NULL; }
    gsize o = 6;
    int n = u16(d + o); o += 2;
    for (int k = 0; k < n && o + 3 <= len; k++) {
        int l = u16(d + o); o += 2;
        char name[16] = { 0 };
        memcpy(name, d + o, (size_t)(l < 15 ? l : 15)); o += (gsize)l;
        int kind = d[o++];
        if (kind == 1) {
            BeltGrid g;
            memset(&g, 0, sizeof g);
            memcpy(g.name, name, sizeof g.name);
            g.nx = u16(d + o); g.ny = u16(d + o + 2); o += 4;
            g.x0 = f32(d + o); g.x1 = f32(d + o + 4); g.y0 = f32(d + o + 8); g.y1 = f32(d + o + 12); o += 16;
            g.d = malloc(sizeof(unsigned short) * (size_t)(g.nx * g.ny));
            for (int q = 0; q < g.nx * g.ny; q++) { g.d[q] = u16(d + o); o += 2; }
            belt.grid = realloc(belt.grid, sizeof(BeltGrid) * (size_t)(belt.ngrid + 1));
            belt.grid[belt.ngrid++] = g;
        } else if (kind == 2) {
            BeltHist h;
            memcpy(h.name, name, sizeof h.name);
            h.n = u16(d + o); o += 2;
            h.x0 = f32(d + o); h.x1 = f32(d + o + 4); o += 8;
            h.d = malloc(sizeof(int) * (size_t)h.n);
            for (int q = 0; q < h.n; q++) { h.d[q] = (int)u32(d + o); o += 4; }
            belt.hist = realloc(belt.hist, sizeof(BeltHist) * (size_t)(belt.nhist + 1));
            belt.hist[belt.nhist++] = h;
        } else if (kind == 3) {
            BeltPoints p;
            memcpy(p.name, name, sizeof p.name);
            p.n = (int)u32(d + o); o += 4;
            p.p = malloc(sizeof(float) * 3 * (size_t)p.n);
            for (int q = 0; q < 3 * p.n; q++) { p.p[q] = f32(d + o); o += 4; }
            belt.pts = realloc(belt.pts, sizeof(BeltPoints) * (size_t)(belt.npts + 1));
            belt.pts[belt.npts++] = p;
        } else break;
    }
    g_free(d);
    belt_state = 1;
    return &belt;
}

const BeltGrid *belt_grid(const Belt *b, const char *name)
{
    for (int k = 0; b && k < b->ngrid; k++) if (!strcmp(b->grid[k].name, name)) return &b->grid[k];
    return NULL;
}

const BeltHist *belt_hist(const Belt *b, const char *name)
{
    for (int k = 0; b && k < b->nhist; k++) if (!strcmp(b->hist[k].name, name)) return &b->hist[k];
    return NULL;
}

const BeltPoints *belt_points(const Belt *b, const char *name)
{
    for (int k = 0; b && k < b->npts; k++) if (!strcmp(b->pts[k].name, name)) return &b->pts[k];
    return NULL;
}

/* ------------------------------------------------------------------ mpc.txt */

static CatEntry *cat;
static int ncat, cat_state;
static char cat_source[128];

const CatEntry *catalog_get(int *n, const char **source)
{
    if (!cat_state) {
        cat_state = -1;
        gsize len;
        guint8 *d = gunzip("mpc.txt.gz", &len);
        if (d) {
            int cap = 30000;
            cat = malloc(sizeof(CatEntry) * (size_t)cap);
            char *s = (char *)d, *end = s + len;
            while (s < end) {
                char *nl = memchr(s, '\n', (size_t)(end - s));
                if (!nl) nl = end;
                *nl = 0;
                if (s[0] == '#') {
                    if (!cat_source[0]) { char *p = s + 1; while (*p == ' ') p++; snprintf(cat_source, sizeof cat_source, "%s", p); }
                } else {
                    char *f[12];
                    int nf = 0;
                    f[nf++] = s;
                    for (char *p = s; *p && nf < 12; p++) if (*p == '|') { *p = 0; f[nf++] = p + 1; }
                    if (nf >= 11) {
                        if (ncat == cap) { cap *= 2; cat = realloc(cat, sizeof(CatEntry) * (size_t)cap); }
                        CatEntry *c = &cat[ncat];
                        snprintf(c->cls, sizeof c->cls, "%s", f[0]);
                        snprintf(c->name, sizeof c->name, "%s", f[1]);
                        snprintf(c->query, sizeof c->query, "%s", f[2]);
                        c->epoch = g_ascii_strtod(f[3], NULL); c->q = g_ascii_strtod(f[4], NULL); c->e = g_ascii_strtod(f[5], NULL);
                        c->tp = g_ascii_strtod(f[6], NULL); c->node = g_ascii_strtod(f[7], NULL);
                        c->peri = g_ascii_strtod(f[8], NULL); c->i = g_ascii_strtod(f[9], NULL);
                        c->h = f[10][0] ? g_ascii_strtod(f[10], NULL) : NAN;
                        ncat++;
                    }
                }
                s = nl + 1;
            }
            g_free(d);
            cat_state = ncat > 0 ? 1 : -1;
        }
    }
    if (n) *n = cat_state > 0 ? ncat : 0;
    if (source) *source = cat_source;
    return cat_state > 0 ? cat : NULL;
}
