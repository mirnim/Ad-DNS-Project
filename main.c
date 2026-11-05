#include <stdio.h>
#include <stdlib.h>
#include <gtk/gtk.h>

int main() {
    GtkWidget *window;
    window = gtk_application_window_new(app);

    gtk_window_present(GTK_WINDOW(window));
    return 0;
}