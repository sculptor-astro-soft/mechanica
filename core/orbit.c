/* Mechanica — órbitas, clones, SBDB y Horizons. Ver orbit.h.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "orbit.h"
#include "json.h"
#include "kepler.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "sas_compat.h"

void mc_orbit_helio_state(const McOrbit *o, double s[6])
{
    mc_state_from_cometary(MC_GM_SUN, o->q, o->e, o->i * MC_DEG, o->node * MC_DEG, o->peri * MC_DEG, o->tp, o->epoch, s);
}

double mc_orbit_value(const McOrbit *o, const char *l)
{
    if (!strcmp(l, "e")) return o->e;
    if (!strcmp(l, "q")) return o->q;
    if (!strcmp(l, "tp")) return o->tp;
    if (!strcmp(l, "node") || !strcmp(l, "om")) return o->node;
    if (!strcmp(l, "peri") || !strcmp(l, "w")) return o->peri;
    if (!strcmp(l, "i")) return o->i;
    if (!strcmp(l, "A1")) return o->has_ng ? o->ng.a1 : 0;
    if (!strcmp(l, "A2")) return o->has_ng ? o->ng.a2 : 0;
    if (!strcmp(l, "A3")) return o->has_ng ? o->ng.a3 : 0;
    return 0;
}

void mc_orbit_set(McOrbit *o, const char *l, double v)
{
    if (!strcmp(l, "e")) o->e = v;
    else if (!strcmp(l, "q")) o->q = v;
    else if (!strcmp(l, "tp")) o->tp = v;
    else if (!strcmp(l, "node") || !strcmp(l, "om")) o->node = v;
    else if (!strcmp(l, "peri") || !strcmp(l, "w")) o->peri = v;
    else if (!strcmp(l, "i")) o->i = v;
    else if (o->has_ng && !strcmp(l, "A1")) o->ng.a1 = v;
    else if (o->has_ng && !strcmp(l, "A2")) o->ng.a2 = v;
    else if (o->has_ng && !strcmp(l, "A3")) o->ng.a3 = v;
}

/* ------------------------------------------------------------------ generador */

static unsigned long long splitmix(unsigned long long *x)
{
    unsigned long long z = (*x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

void mc_rng_seed(McRng *r, unsigned long long seed)
{
    for (int k = 0; k < 4; k++) r->s[k] = splitmix(&seed);
    r->has_spare = 0;
}

static unsigned long long rotl(unsigned long long x, int k) { return (x << k) | (x >> (64 - k)); }

static unsigned long long next(McRng *r)
{
    unsigned long long *s = r->s, res = rotl(s[1] * 5, 7) * 9, t = s[1] << 17;
    s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3]; s[2] ^= t; s[3] = rotl(s[3], 45);
    return res;
}

double mc_rng_uniform(McRng *r) { return ((double)(next(r) >> 11) + 0.5) * (1.0 / 9007199254740992.0); }

double mc_rng_gauss(McRng *r)
{
    if (r->has_spare) { r->has_spare = 0; return r->spare; }
    double u = mc_rng_uniform(r), v = mc_rng_uniform(r);
    double m = sqrt(-2 * log(u));
    r->spare = m * sin(MC_TWO_PI * v);
    r->has_spare = 1;
    return m * cos(MC_TWO_PI * v);
}

/* ------------------------------------------------------------------ clones */

/* L triangular inferior con L Lᵀ = c (con un poco de diagonal si c no es del todo definida positiva). */
static void cholesky(int m, double c[MC_COV_MAX][MC_COV_MAX], double l[MC_COV_MAX][MC_COV_MAX])
{
    double jitter = 0;
    for (int tries = 0; tries < 8; tries++) {
        int ok = 1;
        memset(l, 0, sizeof(double) * MC_COV_MAX * MC_COV_MAX);
        for (int i = 0; i < m && ok; i++)
            for (int j = 0; j <= i; j++) {
                double s = c[i][j] + (i == j ? jitter * c[i][i] : 0);
                for (int k = 0; k < j; k++) s -= l[i][k] * l[j][k];
                if (i == j) {
                    if (s <= 0) { ok = 0; break; }
                    l[i][i] = sqrt(s);
                } else l[i][j] = s / l[j][j];
            }
        if (ok) return;
        jitter = jitter == 0 ? 1e-12 : jitter * 100;
    }
    memset(l, 0, sizeof(double) * MC_COV_MAX * MC_COV_MAX);   /* último recurso: solo la diagonal */
    for (int i = 0; i < m; i++) l[i][i] = sqrt(fabs(c[i][i]));
}

/* Valores y vectores propios (columnas de v) de una matriz simétrica, por rotaciones de Jacobi. */
static void eigen(int m, double c[MC_COV_MAX][MC_COV_MAX], double val[MC_COV_MAX], double v[MC_COV_MAX][MC_COV_MAX])
{
    double a[MC_COV_MAX][MC_COV_MAX];
    memcpy(a, c, sizeof a);
    for (int i = 0; i < m; i++) for (int j = 0; j < m; j++) v[i][j] = i == j;
    for (int sweep = 0; sweep < 100; sweep++) {
        double off = 0;
        for (int p = 0; p < m; p++) for (int q = p + 1; q < m; q++) off += a[p][q] * a[p][q];
        if (off < 1e-300) break;
        for (int p = 0; p < m; p++)
            for (int q = p + 1; q < m; q++) {
                if (fabs(a[p][q]) < 1e-300) continue;
                double th = (a[q][q] - a[p][p]) / (2 * a[p][q]);
                double t = (th >= 0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1));
                double cs = 1 / sqrt(t * t + 1), sn = t * cs;
                for (int k = 0; k < m; k++) {
                    double akp = a[k][p], akq = a[k][q];
                    a[k][p] = cs * akp - sn * akq; a[k][q] = sn * akp + cs * akq;
                }
                for (int k = 0; k < m; k++) {
                    double apk = a[p][k], aqk = a[q][k];
                    a[p][k] = cs * apk - sn * aqk; a[q][k] = sn * apk + cs * aqk;
                }
                for (int k = 0; k < m; k++) {
                    double vkp = v[k][p], vkq = v[k][q];
                    v[k][p] = cs * vkp - sn * vkq; v[k][q] = sn * vkp + cs * vkq;
                }
            }
    }
    for (int i = 0; i < m; i++) val[i] = a[i][i];
}

int mc_clones_make(const McOrbit *o, int n, McCloneMode mode, unsigned long long seed, double sigma, McOrbit *out)
{
    int m = o->ncov;
    if (m < 6 || n <= 0) return 0;
    double mean[MC_COV_MAX];
    for (int r = 0; r < m; r++) mean[r] = mc_orbit_value(o, o->cov_labels[r]);
    double c[MC_COV_MAX][MC_COV_MAX];
    memcpy(c, o->cov, sizeof c);
    if (mode == MC_CLONES_RANDOM) {
        double l[MC_COV_MAX][MC_COV_MAX];
        cholesky(m, c, l);
        McRng rng;
        mc_rng_seed(&rng, seed);
        for (int k = 0; k < n; k++) {
            double z[MC_COV_MAX];
            for (int r = 0; r < m; r++) z[r] = mc_rng_gauss(&rng);
            out[k] = *o;
            out[k].ncov = 0;
            for (int r = 0; r < m; r++) {
                double x = mean[r];
                for (int q = 0; q <= r; q++) x += l[r][q] * z[q];
                mc_orbit_set(&out[k], o->cov_labels[r], x);
            }
        }
        return n;
    }
    /* LOV, en las variables estandarizadas (cada una sobre su σ) para que las unidades no elijan la dirección */
    double sg[MC_COV_MAX], rr[MC_COV_MAX][MC_COV_MAX], val[MC_COV_MAX], vec[MC_COV_MAX][MC_COV_MAX];
    for (int i = 0; i < m; i++) { sg[i] = sqrt(fabs(c[i][i])); if (!(sg[i] > 0)) sg[i] = 1; }
    for (int i = 0; i < m; i++) for (int j = 0; j < m; j++) rr[i][j] = c[i][j] / (sg[i] * sg[j]);
    eigen(m, rr, val, vec);
    int best = 0;
    for (int k = 1; k < m; k++) if (val[k] > val[best]) best = k;
    double sd = sqrt(fabs(val[best]));
    for (int k = 0; k < n; k++) {
        double u = n == 1 ? 0 : -sigma + 2 * sigma * k / (n - 1);
        out[k] = *o;
        out[k].ncov = 0;
        for (int r = 0; r < m; r++) mc_orbit_set(&out[k], o->cov_labels[r], mean[r] + u * sd * sg[r] * vec[r][best]);
    }
    return n;
}

/* ------------------------------------------------------------------ SBDB */

/* Los números del SBDB vienen como texto. */
static double num(const JVal *v)
{
    if (!v) return NAN;
    if (v->type == J_NUM) return v->num;
    if (v->type == J_STR && v->str && v->str[0]) {
        char *end;
        double x = strtod(v->str, &end);
        return end != v->str ? x : NAN;
    }
    return NAN;
}

/* El valor de name en una lista [{"name": …, "value": …}]. */
static double field(const JVal *list, const char *name)
{
    for (int k = 0; k < json_len(list); k++) {
        const JVal *it = json_at(list, k);
        if (!strcmp(json_str(json_get(it, "name"), ""), name)) return num(json_get(it, "value"));
    }
    return NAN;
}

static double either(double a, double b) { return isnan(a) ? b : a; }

int mc_sbdb_parse(const char *text, McSbdbObject *out, char *err, int errlen)
{
    memset(out, 0, sizeof *out);
    JVal *j = json_parse(text);
    if (!j) { snprintf(err, (size_t)errlen, "respuesta del SBDB ilegible"); return -1; }
    int rc = -1;
    const JVal *list = json_get(j, "list");
    if (json_is(list, J_ARR)) {
        err[0] = 0;
        for (int k = 0; k < json_len(list); k++) {
            const JVal *it = json_at(list, k);
            const char *nm = json_str(json_get(it, "name"), json_str(json_get(it, "pdes"), "?"));
            size_t l = strlen(err);
            snprintf(err + l, (size_t)errlen - l, "%s%s", l ? "\n" : "", nm);
        }
        rc = -2;
        goto done;
    }
    const JVal *obj = json_get(j, "object"), *orb = json_get(j, "orbit");
    if (!obj || !orb) {
        snprintf(err, (size_t)errlen, "%s", json_str(json_get(j, "message"), "el SBDB no devolvió una órbita"));
        goto done;
    }
    snprintf(out->name, sizeof out->name, "%s", json_str(json_get(obj, "fullname"), ""));
    char *p = out->name;
    while (*p == ' ') p++;
    memmove(out->name, p, strlen(p) + 1);
    snprintf(out->des, sizeof out->des, "%s", json_str(json_get(obj, "des"), ""));
    snprintf(out->kind, sizeof out->kind, "%s", json_str(json_get(obj, "kind"), ""));
    snprintf(out->orbit_class, sizeof out->orbit_class, "%s", json_str(json_get(json_get(obj, "orbit_class"), "name"), ""));
    out->neo = json_bool(json_get(obj, "neo"), 0);
    out->pha = json_bool(json_get(obj, "pha"), 0);
    out->comet = out->kind[0] == 'c';

    McOrbit *o = &out->orbit;
    const JVal *el = json_get(orb, "elements"), *pars = json_get(orb, "model_pars");
    o->epoch = num(json_get(orb, "epoch"));
    o->e = field(el, "e"); o->q = field(el, "q"); o->tp = field(el, "tp");
    o->node = either(field(el, "om"), field(el, "node"));
    o->peri = either(field(el, "w"), field(el, "peri"));
    o->i = field(el, "i");
    double a1 = field(pars, "A1"), a2 = field(pars, "A2"), a3 = field(pars, "A3");
    if (!isnan(a1) || !isnan(a2) || !isnan(a3)) {
        McNonGrav base = out->comet ? mc_nongrav_comet(0, 0, 0) : mc_nongrav_asteroid(0, 0, 0);
        base.a1 = isnan(a1) ? 0 : a1; base.a2 = isnan(a2) ? 0 : a2; base.a3 = isnan(a3) ? 0 : a3;
        base.alpha = either(field(pars, "ALN"), base.alpha);
        base.r0 = either(field(pars, "R0"), base.r0);
        base.m = either(field(pars, "NM"), base.m);
        base.n = either(field(pars, "NN"), base.n);
        base.k = either(field(pars, "NK"), base.k);
        o->ng = base;
        o->has_ng = 1;
    }
    /* la covarianza trae su propia época y sus elementos (casi siempre los mismos); los clones van alrededor de esos */
    const JVal *cv = json_get(orb, "covariance");
    if (cv) {
        const JVal *labels = json_get(cv, "labels"), *data = json_get(cv, "data"), *ce = json_get(cv, "elements");
        int m = json_len(labels);
        if (m >= 6 && m <= MC_COV_MAX && json_len(data) == m) {
            int ok = 1;
            for (int r = 0; r < m && ok; r++) {
                const JVal *row = json_at(data, r);
                if (json_len(row) != m) ok = 0;
                for (int c = 0; c < m && ok; c++) {
                    o->cov[r][c] = num(json_at(row, c));
                    if (isnan(o->cov[r][c])) ok = 0;
                }
                const char *lb = json_str(json_at(labels, r), "");
                snprintf(o->cov_labels[r], sizeof o->cov_labels[r], "%s",
                         !strcmp(lb, "om") ? "node" : !strcmp(lb, "w") ? "peri" : lb);
            }
            if (ok) {
                o->ncov = m;
                double ce_ep = num(json_get(cv, "epoch"));
                if (!isnan(ce_ep)) o->epoch = ce_ep;
                o->e = either(field(ce, "e"), o->e);
                o->q = either(field(ce, "q"), o->q);
                o->tp = either(field(ce, "tp"), o->tp);
                o->node = either(either(field(ce, "node"), field(ce, "om")), o->node);
                o->peri = either(either(field(ce, "peri"), field(ce, "w")), o->peri);
                o->i = either(field(ce, "i"), o->i);
                if (o->has_ng) {
                    o->ng.a1 = either(field(ce, "A1"), o->ng.a1);
                    o->ng.a2 = either(field(ce, "A2"), o->ng.a2);
                    o->ng.a3 = either(field(ce, "A3"), o->ng.a3);
                }
            } else o->ncov = 0;
        }
    }
    if (isnan(o->e) || isnan(o->q) || isnan(o->tp) || isnan(o->epoch) || isnan(o->i) || isnan(o->node) || isnan(o->peri)) {
        snprintf(err, (size_t)errlen, "la órbita del SBDB está incompleta");
        goto done;
    }
    const JVal *phys = json_get(j, "phys_par");
    double dia = field(phys, "diameter");
    out->radius_km = isnan(dia) ? NAN : dia / 2;
    /* notas de la determinación orbital: arco, observaciones, código de condición */
    const char *arc = json_str(json_get(orb, "data_arc"), ""), *nobs = json_str(json_get(orb, "n_obs_used"), ""),
               *cc = json_str(json_get(orb, "condition_code"), "");
    int w = 0;
    if (arc[0]) w += snprintf(out->notes + w, sizeof out->notes - (size_t)w, "arc %s d", arc);
    if (nobs[0] && w < (int)sizeof out->notes)
        w += snprintf(out->notes + w, sizeof out->notes - (size_t)w, "%s%s obs", w ? " · " : "", nobs);
    if (cc[0] && w < (int)sizeof out->notes)
        snprintf(out->notes + w, sizeof out->notes - (size_t)w, "%sU=%s", w ? " · " : "", cc);
    rc = 0;
done:
    json_free(j);
    return rc;
}

int mc_horizons_parse(const char *text, double s[6])
{
    JVal *j = json_parse(text);
    if (!j) return -1;
    const char *res = json_str(json_get(j, "result"), NULL);
    int rc = -1;
    const char *a = res ? strstr(res, "$$SOE") : NULL;
    if (a) {
        a += 5;
        while (*a == '\n' || *a == ' ' || *a == '\r') a++;
        /* JD, fecha, x, y, z, vx, vy, vz */
        const char *p = a;
        int comma = 0;
        while (*p && comma < 2) if (*p++ == ',') comma++;
        if (comma == 2) {
            int k = 0;
            while (k < 6) {
                char *end;
                s[k] = strtod(p, &end);
                if (end == p) break;
                k++;
                p = end;
                while (*p == ' ' || *p == ',') p++;
            }
            if (k == 6) rc = 0;
        }
    }
    json_free(j);
    return rc;
}

const char *mc_horizons_command(McBodyId b)
{
    switch (b) {
    case MC_MERCURY: return "1";
    case MC_VENUS: return "2";
    case MC_EMB: return "3";
    case MC_EARTH: return "399";
    case MC_MOON: return "301";
    case MC_MARS: return "4";
    case MC_JUPITER: return "5";
    case MC_SATURN: return "6";
    case MC_URANUS: return "7";
    case MC_NEPTUNE: return "8";
    default: return "10";
    }
}

static void urlenc(const char *s, char *o, int len)
{
    int k = 0;
    for (; *s && k < len - 4; s++) {
        unsigned char c = (unsigned char)*s;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_')
            o[k++] = (char)c;
        else k += snprintf(o + k, (size_t)(len - k), "%%%02X", c);
    }
    o[k] = 0;
}

void mc_sbdb_url(const char *query, char *url, int len)
{
    char q[256];
    while (*query == ' ') query++;
    urlenc(query, q, sizeof q);
    snprintf(url, (size_t)len, "https://ssd-api.jpl.nasa.gov/sbdb.api?sstr=%s&cov=mat&phys-par=1&full-prec=1", q);
}

void mc_horizons_url(McBodyId b, double jd, char *url, int len)
{
    snprintf(url, (size_t)len,
             "https://ssd.jpl.nasa.gov/api/horizons.api?format=json&COMMAND=%%27%s%%27&OBJ_DATA=%%27NO%%27"
             "&MAKE_EPHEM=%%27YES%%27&EPHEM_TYPE=%%27VECTORS%%27&CENTER=%%27500@10%%27&TLIST=%%27%.6f%%27"
             "&TLIST_TYPE=%%27JD%%27&REF_PLANE=%%27ECLIPTIC%%27&REF_SYSTEM=%%27ICRF%%27&OUT_UNITS=%%27AU-D%%27"
             "&VEC_TABLE=%%272%%27&CSV_FORMAT=%%27YES%%27&VEC_LABELS=%%27NO%%27",
             mc_horizons_command(b), jd);
}

char *mc_fetch(const char *url, char *err, int errlen)
{
    const char *tools[2][8] = {
        { "curl", "-sS", "-L", "--max-time", "60", "-A", "Mechanica (Sculptor Astro Soft)", NULL },
        { "wget", "-q", "-O", "-", "--timeout=60", "-U", "Mechanica (Sculptor Astro Soft)", NULL },
    };
#ifdef _WIN32
    /* Windows: sin fork; curl.exe va junto al programa, sin ventana */
    for (int t = 0; t < 2; t++) {
        const char *argv[10];
        int k = 0;
        for (; tools[t][k]; k++) argv[k] = tools[t][k];
        argv[k++] = url;
        argv[k] = NULL;
        int code = -1;
        size_t n = 0;
        char *buf = sas_capture((char *const *)argv, &n, &code);
        if (buf && code == 0 && n > 0) return buf;
        free(buf);
        if (code == 127) continue;
        snprintf(err, (size_t)errlen, "%s terminó con error %d bajando %s", tools[t][0], code, url);
        return NULL;
    }
#else
    for (int t = 0; t < 2; t++) {
        int fd[2];
        if (pipe(fd) < 0) break;
        pid_t pid = fork();
        if (pid < 0) { close(fd[0]); close(fd[1]); break; }
        if (pid == 0) {
            dup2(fd[1], 1);
            close(fd[0]); close(fd[1]);
            const char *argv[10];
            int k = 0;
            for (; tools[t][k]; k++) argv[k] = tools[t][k];
            argv[k++] = url;
            argv[k] = NULL;
            execvp(argv[0], (char *const *)argv);
            _exit(127);
        }
        close(fd[1]);
        size_t cap = 65536, n = 0;
        char *buf = malloc(cap);
        ssize_t r;
        while ((r = read(fd[0], buf + n, cap - n - 1)) > 0 || (r < 0 && errno == EINTR)) {
            if (r < 0) continue;
            n += (size_t)r;
            if (cap - n < 4096) { cap *= 2; buf = realloc(buf, cap); }
        }
        close(fd[0]);
        int st = 0;
        waitpid(pid, &st, 0);
        buf[n] = 0;
        if (WIFEXITED(st) && WEXITSTATUS(st) == 0 && n > 0) return buf;
        free(buf);
        if (WIFEXITED(st) && WEXITSTATUS(st) == 127) continue;   /* no está: probar el otro */
        snprintf(err, (size_t)errlen, "%s terminó con error %d bajando %s", tools[t][0],
                 WIFEXITED(st) ? WEXITSTATUS(st) : -1, url);
        return NULL;
    }
#endif
    snprintf(err, (size_t)errlen, "no se encontró curl ni wget para bajar %s", url);
    return NULL;
}
