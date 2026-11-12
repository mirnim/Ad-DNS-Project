#include <stdio.h>
#include <gtk/gtk.h>
#include "gui.h"
#include "../errors.h"
#include "../DNS/dns_server.h"
#include "../print_errors.h"

static GtkWidget* build_dns_elements() {
    GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 100);
    GtkWidget* hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 40);
    GtkWidget* dns_switch = gtk_switch_new();
    gtk_box_append(GTK_BOX(vbox), hbox);
    
    gtk_widget_set_halign(dns_switch, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(hbox), dns_switch);
    
    return vbox;
}

static GtkWidget* build_tab_switcher() {
    GtkWidget* tab_switcher = gtk_stack_switcher_new();
    return tab_switcher;
}

static GtkWidget* build_stack() {
    GtkWidget* stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(stack), GTK_STACK_TRANSITION_TYPE_SLIDE_LEFT_RIGHT);
    gtk_stack_set_transition_duration(GTK_STACK(stack), 300);

    gtk_stack_add_titled(GTK_STACK(stack), build_dns_elements(), "dns", "DNS Page");
    gtk_stack_add_titled(GTK_STACK(stack), gtk_label_new("White/blacklist page"), "list", "Whitelist/Blacklist");
    gtk_stack_add_titled(GTK_STACK(stack), gtk_label_new("Settings page"), "settings", "Settings");
    
    return stack;
}

static GtkWidget* build_gui() {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    
    GtkWidget *tab_switcher = build_tab_switcher();
    GtkWidget *stack = build_stack();

    gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(tab_switcher), GTK_STACK(stack));

    gtk_box_append(GTK_BOX(vbox), tab_switcher);   
    gtk_box_append(GTK_BOX(vbox), stack);

    return vbox;
}

static void activate(GtkApplication *app, gpointer data) {
    (void)data;

    GtkWidget *window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "Ad-DNS Program");
    gtk_window_set_default_size(GTK_WINDOW(window), 800, 800);

    gtk_window_set_child(GTK_WINDOW(window), build_gui());

    gtk_window_present(GTK_WINDOW(window));
}

ErrorEnum gui_start() {
    GtkApplication* app = gtk_application_new("com.addns.app", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    
    int status = g_application_run(G_APPLICATION(app), 0, NULL);
    
    g_object_unref(app);
    
    return (!status) ? ERR_OK : ERR_GUI_INIT_FAILED;
}