/* Mechanica — diálogos: preferencias, teclas, acerca de.
 * Copyright (C) 2026 Sculptor Astro Soft. GPL v3 o posterior. */
#include "app.h"
#include "version.h"
#include "i18n.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void mc_message(App *a, GtkMessageType t, const char *fmt, ...)
{
    char s[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s, sizeof s, fmt, ap);
    va_end(ap);
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(a->win), GTK_DIALOG_MODAL, t, GTK_BUTTONS_CLOSE, "%s", s);
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
}

static GtkWidget *row(GtkWidget *t, int r, const char *label, GtkWidget *w)
{
    GtkWidget *l = gtk_label_new(label);
    gtk_misc_set_alignment(GTK_MISC(l), 0, 0.5);
    gtk_table_attach(GTK_TABLE(t), l, 0, 1, r, r + 1, GTK_FILL, GTK_FILL, 4, 3);
    gtk_table_attach(GTK_TABLE(t), w, 1, 2, r, r + 1, GTK_EXPAND | GTK_FILL, GTK_FILL, 4, 3);
    return w;
}

void mc_prefs_dialog(App *a)
{
    Settings *s = &a->st;
    GtkWidget *dlg = gtk_dialog_new_with_buttons(_("Preferencias"), GTK_WINDOW(a->win), GTK_DIALOG_MODAL,
                                                 GTK_STOCK_CANCEL, GTK_RESPONSE_CANCEL, GTK_STOCK_OK, GTK_RESPONSE_OK, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_OK);
    GtkWidget *t = gtk_table_new(5, 2, FALSE);
    gtk_container_set_border_width(GTK_CONTAINER(t), 10);
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dlg))), t, TRUE, TRUE, 0);
    int r = 0;
    GtkWidget *spl = row(t, r++, "", gtk_check_button_new_with_mnemonic(_("Mostrar la _presentación al iniciar")));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(spl), s->splash);
    GtkWidget *thm = row(t, r++, "", gtk_check_button_new_with_mnemonic(_("Tema «Clásico _Unix» (Motif / NeXT)")));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(thm), s->classic_theme);
    GtkWidget *lang = row(t, r++, _("Idioma:"), i18n_combo_new());
    GtkWidget *hint = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(hint), _("<small>El idioma es el mismo para todas las apps de Sculptor Astro Soft.</small>"));
    gtk_misc_set_alignment(GTK_MISC(hint), 0, 0.5);
    gtk_table_attach(GTK_TABLE(t), hint, 0, 2, r, r + 1, GTK_FILL, GTK_FILL, 4, 6);
    gtk_widget_show_all(dlg);
    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_OK) {
        s->splash = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(spl));
        int theme = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(thm));
        int changed = theme != s->classic_theme;
        s->classic_theme = theme;
        settings_save(s);
        if (changed) app_apply_theme(a);
        if (i18n_combo_apply(lang)) i18n_restart_notice(GTK_WINDOW(dlg));
    }
    gtk_widget_destroy(dlg);
}

void mc_keys_dialog(App *a)
{
    static const char *K[][2] = {
        { "1 … 6", N_("Resumen, Gráficas, Órbitas, Rotante, Resonancias, Encuentros (las que haya)") },
        { "/", N_("buscar un objeto") },
        { N_("Supr"), N_("en «Integraciones»: borrar la integración elegida") },
        { N_("P / F11"), N_("pantalla completa") },
        { N_("Esc"), N_("salir de la pantalla completa o de la búsqueda") },
        { "F1", N_("esta lista") }, { "Ctrl+Q", N_("salir") },
    };
    GString *s = g_string_new("");
    for (size_t i = 0; i < sizeof K / sizeof *K; i++)
        g_string_append_printf(s, "<tt><b>%-12s</b></tt> %s\n", _(K[i][0]), _(K[i][1]));
    g_string_append(s, _("\nLas teclas de una letra no actúan mientras se escribe en un campo."));
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(a->win), GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_CLOSE, NULL);
    gtk_window_set_title(GTK_WINDOW(d), _("Teclas"));
    gtk_message_dialog_set_markup(GTK_MESSAGE_DIALOG(d), s->str);
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    g_string_free(s, TRUE);
}

void mc_about_dialog(App *a)
{
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(a->win), GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_NONE,
               _("Mechanica %s\nOrbits, integrated over the ages\n\n"
                 "Integración numérica de 2, 3 y N cuerpos: asteroides, cometas y planetas, con clones, encuentros "
                 "cercanos y resonancias. La versión de escritorio de Orbit Lab.\n\n"
                 "Sculptor Astro Soft · software libre, GPL v3 o posterior.\n"
                 "Los algoritmos y sus trabajos: Ayuda → Referencias."),
               MC_VERSION);
    gtk_dialog_add_button(GTK_DIALOG(d), _("Referencias…"), 1);
    gtk_dialog_add_button(GTK_DIALOG(d), GTK_STOCK_CLOSE, GTK_RESPONSE_CLOSE);
    int r = gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    if (r == 1) mc_refs_dialog(a);
}
