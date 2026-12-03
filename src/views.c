/* Mechanica — las páginas de los resultados. Ver views.h.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "plot.h"
#include "i18n.h"

#include <stdlib.h>

void views_build(Views *v)
{
    v->page[PAGE_PLOTS] = plotview_build(v);
    v->page[PAGE_ORBITS] = orbitview_build(v);
    v->page[PAGE_ROTATING] = rotview_build(v);
    v->page[PAGE_RESONANCES] = resview_build(v);
    v->page[PAGE_ENCOUNTERS] = encview_build(v);
}

void views_stop(Views *v)
{
    orbitview_stop(v);
    rotview_stop(v);
}

void views_set_run(Views *v, RunData *r)
{
    views_stop(v);
    RunData *old = v->run;
    v->run = r;
    plotview_set_run(v);
    orbitview_set_run(v);
    rotview_set_run(v);
    resview_set_run(v);
    encview_set_run(v);
    rd_free(old);
}

int views_page_applies(const Views *v, int page)
{
    if (!v->run) return page == PAGE_SUMMARY || page == PAGE_PLOTS || page == PAGE_ORBITS;
    int p = v->run->problem;
    switch (page) {
    case PAGE_ROTATING: return p == MC_PROBLEM_THREE;
    case PAGE_RESONANCES: return p == MC_PROBLEM_N;
    case PAGE_ENCOUNTERS: return p != MC_PROBLEM_TWO;
    default: return 1;
    }
}
