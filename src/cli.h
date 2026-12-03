/* Mechanica — línea de comandos sin ventana.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#ifndef MC_CLI_H
#define MC_CLI_H

int mc_cli_wants(int argc, char **argv);   /* 1 si hay una acción sin ventana */
int mc_cli_run(int argc, char **argv);

#endif
