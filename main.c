#include <stdio.h>
#include <stdlib.h>
#include <gtk/gtk.h>
#include "DNS/dns_server.h"

// dns_main() loops forever, so run it on a background thread
// instead of blocking the GTK main loop.
static gpointer dns_thread(gpointer data) {
    (void)data;
    dns_server();
    return NULL;
}

static void activate(GtkApplication *app) {
    GtkWidget *window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "Simple");
    gtk_window_present(GTK_WINDOW(window));
}

int main(int argc, char **argv) {
    GtkApplication *app = gtk_application_new("org.gtk.simple", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);

    GThread *thread = g_thread_new("dns-server", dns_thread, NULL);
    g_thread_unref(thread); // let it run detached

    int status = g_application_run(G_APPLICATION(app), argc, argv);

    g_object_unref(app);
    return status;
}
