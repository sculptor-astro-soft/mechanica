/* Mechanica — run.json: la corrida completa, con las órbitas y sus covarianzas, para repetirla o correrla con --run.
 * Las claves van en inglés y los números con todas sus cifras (lo que va a archivos no se traduce).
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "run.h"
#include "json.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const McBodyId PLANET_ORDER[8] = { MC_MERCURY, MC_VENUS, MC_EARTH, MC_MARS, MC_JUPITER, MC_SATURN, MC_URANUS,
                                          MC_NEPTUNE };
static const char *FIELD_KEYS[5] = { "asteroidal", "cometary", "cartesian", "extremes", "tisserand" };

static void jstr(FILE *f, const char *s)
{
    fputc('"', f);
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') fputc('\\', f);
        if ((unsigned char)*s < 0x20) { fprintf(f, "\\u%04x", *s); continue; }
        fputc(*s, f);
    }
    fputc('"', f);
}

static void jnum(FILE *f, double x)
{
    if (isfinite(x)) fprintf(f, "%.17g", x); else fputs("null", f);
}

static McBodyId body_of(const char *key)
{
    for (int k = 0; k < MC_NBODIES; k++) if (!strcmp(MC_BODIES[k].key, key)) return (McBodyId)k;
    return MC_NBODIES;
}

int mc_run_config_write(const McRunConfig *c, const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "{\n  \"program\": \"Mechanica\",\n  \"title\": ");
    jstr(f, c->title);
    fprintf(f, ",\n  \"problem\": \"%s\",\n",
            c->problem == MC_PROBLEM_TWO ? "two" : c->problem == MC_PROBLEM_THREE ? "three" : "n");
    fprintf(f, "  \"planet\": \"%s\",\n  \"circular\": %s,\n", MC_BODIES[c->planet3].key, c->circular3 ? "true" : "false");
    fprintf(f, "  \"planets\": [");
    int first = 1;
    for (int k = 0; k < 8; k++)
        if (c->perturbers.planets & (1u << PLANET_ORDER[k])) {
            fprintf(f, "%s\"%s\"", first ? "" : ", ", MC_BODIES[PLANET_ORDER[k]].key);
            first = 0;
        }
    fprintf(f, "],\n  \"moon\": %s,\n  \"relativity\": %s,\n  \"horizons\": %s,\n  \"years\": ",
            c->perturbers.moon ? "true" : "false", c->gr ? "true" : "false", c->want_horizons ? "true" : "false");
    jnum(f, c->years);
    fprintf(f, ",\n  \"step_days\": ");
    jnum(f, c->step_days);
    fprintf(f, ",\n  \"start_jd\": ");
    jnum(f, c->start);
    fprintf(f, ",\n  \"epsilon\": %.3g,\n  \"seed\": %llu,\n  \"threads\": %d,\n", c->epsilon, c->seed, c->threads);
    fprintf(f, "  \"output\": { \"interval_days\": ");
    jnum(f, c->out.interval_days);
    fprintf(f, ", \"fields\": [");
    first = 1;
    for (int k = 0; k < 5; k++)
        if (c->out.fields & (1u << k)) { fprintf(f, "%s\"%s\"", first ? "" : ", ", FIELD_KEYS[k]); first = 0; }
    fprintf(f, "], \"format\": \"%s\", \"energy\": %s, \"planets\": %s },\n",
            c->out.format == MC_FORMAT_CSV ? "csv" : c->out.format == MC_FORMAT_BIN64 ? "float64" : "float32",
            c->out.energy ? "true" : "false", c->out.planets ? "true" : "false");
    fprintf(f, "  \"events\": { \"hill_factor\": %.6g, \"r_max_au\": %.6g, \"max_records\": %d },\n", c->rules.hill_factor,
            c->rules.r_max, c->rules.max_records);
    if (c->have_planet_states) {
        fprintf(f, "  \"planet_states\": {");
        first = 1;
        for (int b = 1; b < MC_NBODIES; b++) {
            if (isnan(c->planet_states[b][0])) continue;
            fprintf(f, "%s\n    \"%s\": [", first ? "" : ",", MC_BODIES[b].key);
            for (int j = 0; j < 6; j++) { if (j) fputs(", ", f); jnum(f, c->planet_states[b][j]); }
            fputc(']', f);
            first = 0;
        }
        fprintf(f, "\n  },\n");
    }
    fprintf(f, "  \"objects\": [\n");
    for (int k = 0; k < c->nobjects; k++) {
        const McObjectSpec *o = &c->objects[k];
        const McOrbit *r = &o->orbit;
        fprintf(f, "    {\n      \"name\": ");
        jstr(f, o->name);
        fprintf(f, ", \"des\": ");
        jstr(f, o->des);
        fprintf(f, ", \"comet\": %s,\n      \"clones\": %d, \"clone_mode\": \"%s\", \"nongrav\": %s, \"nongrav_years\": ",
                o->comet ? "true" : "false", o->clones, o->clone_mode == MC_CLONES_LOV ? "lov" : "random",
                o->use_ng ? "true" : "false");
        jnum(f, o->ng_years);
        fprintf(f, ",\n      \"orbit\": { \"epoch\": ");
        jnum(f, r->epoch);
        const char *k6[6] = { "e", "q", "tp", "node", "peri", "i" };
        double v6[6] = { r->e, r->q, r->tp, r->node, r->peri, r->i };
        for (int q = 0; q < 6; q++) { fprintf(f, ", \"%s\": ", k6[q]); jnum(f, v6[q]); }
        if (r->has_ng) {
            const McNonGrav *g = &r->ng;
            fprintf(f, ",\n        \"nongrav\": { \"A1\": %.17g, \"A2\": %.17g, \"A3\": %.17g, \"alpha\": %.17g, \"r0\": %.17g, "
                       "\"m\": %.17g, \"n\": %.17g, \"k\": %.17g }", g->a1, g->a2, g->a3, g->alpha, g->r0, g->m, g->n, g->k);
        }
        if (r->ncov >= 6) {
            fprintf(f, ",\n        \"covariance\": { \"labels\": [");
            for (int q = 0; q < r->ncov; q++) fprintf(f, "%s\"%s\"", q ? ", " : "", r->cov_labels[q]);
            fprintf(f, "], \"matrix\": [");
            for (int i = 0; i < r->ncov; i++) {
                fprintf(f, "%s\n          [", i ? "," : "");
                for (int j = 0; j < r->ncov; j++) { if (j) fputs(", ", f); jnum(f, r->cov[i][j]); }
                fputc(']', f);
            }
            fprintf(f, "] }");
        }
        fprintf(f, " }\n    }%s\n", k + 1 < c->nobjects ? "," : "");
    }
    fprintf(f, "  ]\n}\n");
    return fclose(f) == 0 ? 0 : -1;
}

static double num(const JVal *v, double def)
{
    if (!v || v->type == J_NULL) return def;
    return json_num(v, def);
}

int mc_run_config_read(McRunConfig *c, const char *path, char *err, int errlen)
{
    mc_run_config_default(c);
    JVal *j = json_load(path);
    if (!j || j->type != J_OBJ) {
        snprintf(err, (size_t)errlen, "no se puede leer %s como JSON", path);
        json_free(j);
        return -1;
    }
    snprintf(c->title, sizeof c->title, "%s", json_str(json_get(j, "title"), ""));
    const char *pr = json_str(json_get(j, "problem"), "n");
    c->problem = !strcmp(pr, "two") ? MC_PROBLEM_TWO : !strcmp(pr, "three") ? MC_PROBLEM_THREE : MC_PROBLEM_N;
    McBodyId p3 = body_of(json_str(json_get(j, "planet"), "jupiter"));
    if (p3 != MC_NBODIES && p3 != MC_SUN) c->planet3 = p3;
    c->circular3 = json_bool(json_get(j, "circular"), 1);
    const JVal *pl = json_get(j, "planets");
    if (json_is(pl, J_ARR)) {
        c->perturbers.planets = 0;
        for (int k = 0; k < json_len(pl); k++) {
            McBodyId b = body_of(json_str(json_at(pl, k), ""));
            if (b == MC_EMB) b = MC_EARTH;
            if (b != MC_NBODIES && b != MC_SUN && b != MC_MOON) c->perturbers.planets |= 1u << b;
        }
    }
    c->perturbers.moon = json_bool(json_get(j, "moon"), 0);
    c->want_horizons = json_bool(json_get(j, "horizons"), 0);
    c->gr = json_bool(json_get(j, "relativity"), c->problem == MC_PROBLEM_N);
    c->years = num(json_get(j, "years"), c->years);
    c->step_days = num(json_get(j, "step_days"), NAN);
    c->start = num(json_get(j, "start_jd"), NAN);
    c->epsilon = num(json_get(j, "epsilon"), c->epsilon);
    c->seed = (unsigned long long)num(json_get(j, "seed"), 1);
    c->threads = (int)num(json_get(j, "threads"), 0);
    const JVal *o = json_get(j, "output");
    if (o) {
        c->out.interval_days = num(json_get(o, "interval_days"), NAN);
        const JVal *fl = json_get(o, "fields");
        if (json_is(fl, J_ARR)) {
            c->out.fields = 0;
            for (int k = 0; k < json_len(fl); k++)
                for (int q = 0; q < 5; q++)
                    if (!strcmp(json_str(json_at(fl, k), ""), FIELD_KEYS[q])) c->out.fields |= 1u << q;
        }
        const char *fm = json_str(json_get(o, "format"), "csv");
        c->out.format = !strcmp(fm, "float64") ? MC_FORMAT_BIN64 : !strcmp(fm, "float32") ? MC_FORMAT_BIN32 : MC_FORMAT_CSV;
        c->out.energy = json_bool(json_get(o, "energy"), 1);
        c->out.planets = json_bool(json_get(o, "planets"), 1);
    }
    const JVal *ev = json_get(j, "events");
    if (ev) {
        c->rules.hill_factor = num(json_get(ev, "hill_factor"), c->rules.hill_factor);
        c->rules.r_max = num(json_get(ev, "r_max_au"), c->rules.r_max);
        c->rules.max_records = (int)num(json_get(ev, "max_records"), c->rules.max_records);
    }
    const JVal *ps = json_get(j, "planet_states");
    if (json_is(ps, J_OBJ)) {
        for (int b = 0; b < MC_NBODIES; b++) c->planet_states[b][0] = NAN;
        for (int k = 0; k < ps->n; k++) {
            McBodyId b = body_of(ps->keys[k]);
            const JVal *v = ps->items[k];
            if (b == MC_NBODIES || json_len(v) != 6) continue;
            for (int q = 0; q < 6; q++) c->planet_states[b][q] = num(json_at(v, q), NAN);
            c->have_planet_states = 1;
        }
    }
    const JVal *obs = json_get(j, "objects");
    int n = json_len(obs);
    c->objects = calloc((size_t)(n ? n : 1), sizeof(McObjectSpec));
    for (int k = 0; k < n; k++) {
        const JVal *ob = json_at(obs, k), *r = json_get(ob, "orbit");
        McObjectSpec *s = &c->objects[c->nobjects];
        snprintf(s->name, sizeof s->name, "%s", json_str(json_get(ob, "name"), "?"));
        snprintf(s->des, sizeof s->des, "%s", json_str(json_get(ob, "des"), ""));
        s->comet = json_bool(json_get(ob, "comet"), 0);
        s->clones = (int)num(json_get(ob, "clones"), 0);
        if (s->clones < 0) s->clones = 0;
        if (s->clones > MC_CLONES_MAX_RUN) s->clones = MC_CLONES_MAX_RUN;
        s->clone_mode = !strcmp(json_str(json_get(ob, "clone_mode"), "random"), "lov") ? MC_CLONES_LOV : MC_CLONES_RANDOM;
        s->use_ng = json_bool(json_get(ob, "nongrav"), 1);
        s->ng_years = num(json_get(ob, "nongrav_years"), NAN);
        McOrbit *orb = &s->orbit;
        orb->epoch = num(json_get(r, "epoch"), NAN);
        orb->e = num(json_get(r, "e"), NAN);
        orb->q = num(json_get(r, "q"), NAN);
        orb->tp = num(json_get(r, "tp"), NAN);
        orb->node = num(json_get(r, "node"), NAN);
        orb->peri = num(json_get(r, "peri"), NAN);
        orb->i = num(json_get(r, "i"), NAN);
        const JVal *g = json_get(r, "nongrav");
        if (g) {
            orb->has_ng = 1;
            orb->ng = s->comet ? mc_nongrav_comet(0, 0, 0) : mc_nongrav_asteroid(0, 0, 0);
            orb->ng.a1 = num(json_get(g, "A1"), 0); orb->ng.a2 = num(json_get(g, "A2"), 0); orb->ng.a3 = num(json_get(g, "A3"), 0);
            orb->ng.alpha = num(json_get(g, "alpha"), orb->ng.alpha); orb->ng.r0 = num(json_get(g, "r0"), orb->ng.r0);
            orb->ng.m = num(json_get(g, "m"), orb->ng.m); orb->ng.n = num(json_get(g, "n"), orb->ng.n);
            orb->ng.k = num(json_get(g, "k"), orb->ng.k);
        }
        const JVal *cv = json_get(r, "covariance");
        if (cv) {
            const JVal *lb = json_get(cv, "labels"), *mx = json_get(cv, "matrix");
            int m = json_len(lb);
            if (m >= 6 && m <= MC_COV_MAX && json_len(mx) == m) {
                orb->ncov = m;
                for (int a = 0; a < m; a++) {
                    snprintf(orb->cov_labels[a], sizeof orb->cov_labels[a], "%s", json_str(json_at(lb, a), ""));
                    for (int b = 0; b < m; b++) orb->cov[a][b] = num(json_at(json_at(mx, a), b), 0);
                }
            }
        }
        if (isnan(orb->epoch) || isnan(orb->e) || isnan(orb->q) || isnan(orb->tp) || isnan(orb->i) || isnan(orb->node) ||
            isnan(orb->peri)) {
            snprintf(err, (size_t)errlen, "%s: la órbita de «%s» está incompleta", path, s->name);
            json_free(j);
            mc_run_config_free(c);
            return -1;
        }
        c->nobjects++;
    }
    json_free(j);
    if (!c->nobjects) { snprintf(err, (size_t)errlen, "%s: la integración no tiene objetos", path); return -1; }
    return 0;
}
