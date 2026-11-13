#include <stdio.h>
#include <string.h>
#include <gtk/gtk.h>
#include "gui.h"
#include "../errors.h"
#include "../DNS/dns_server.h"
#include "../print_errors.h"
#include "../Core/app_state.h"
#include "../List/domain_list.h"
#include "../List/ip_domain.h"
#include "../Settings/settings.h"

static GtkWidget* build_dns_elements() {
    GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 100);
    GtkWidget* hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 20);
    GtkWidget* dns_switch = gtk_switch_new();
    GtkWidget* dns_switch_label = gtk_label_new("DNS Server Activate");
    gtk_widget_add_css_class(dns_switch_label, "title-2");
    gtk_widget_add_css_class(dns_switch, "big-switch");

    gtk_box_append(GTK_BOX(vbox), hbox);

    gtk_widget_set_halign(hbox, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(hbox), dns_switch);
    gtk_box_append(GTK_BOX(hbox), dns_switch_label);

    return vbox;
}

// Blacklist/whitelist editor ------------------------------------------------
//
// g_blacklist/g_whitelist are shared with the DNS thread (Core/app_state.h),
// so every read or write below goes through g_state_mutex.

typedef struct {
    DomainListStruct *list;
    const char *path;
    GtkListBox *listbox;
} ListCtx;

typedef struct {
    ListCtx *ctx;
    char domain[MAX_DOMAIN_SIZE];
} RowCtx;

typedef struct {
    ListCtx *ctx;
    GtkEntry *entry;
} AddCtx;

static void refresh_listbox(ListCtx *ctx);

static void on_remove_domain_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    RowCtx *rctx = (RowCtx *)user_data;

    g_mutex_lock(&g_state_mutex);
    list_remove(rctx->ctx->list, rctx->domain);
    list_save(rctx->ctx->list, rctx->ctx->path);
    g_mutex_unlock(&g_state_mutex);

    refresh_listbox(rctx->ctx);
}

static void on_add_domain_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    AddCtx *actx = (AddCtx *)user_data;
    const char *text = gtk_editable_get_text(GTK_EDITABLE(actx->entry));
    if (text == NULL || text[0] == '\0') return;

    g_mutex_lock(&g_state_mutex);
    ErrorEnum err = list_add(actx->ctx->list, text);
    if (err == ERR_OK) list_save(actx->ctx->list, actx->ctx->path);
    g_mutex_unlock(&g_state_mutex);

    if (err != ERR_OK) return;
    gtk_editable_set_text(GTK_EDITABLE(actx->entry), "");
    refresh_listbox(actx->ctx);
}

static void refresh_listbox(ListCtx *ctx) {
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(GTK_WIDGET(ctx->listbox))) != NULL) {
        gtk_list_box_remove(ctx->listbox, child);
    }

    g_mutex_lock(&g_state_mutex);
    int n = ctx->list->length;
    char (*snapshot)[MAX_DOMAIN_SIZE] = g_malloc(sizeof(char[MAX_DOMAIN_SIZE]) * (n > 0 ? n : 1));
    for (int i = 0; i < n; i++) {
        strncpy(snapshot[i], ctx->list->domains[i], MAX_DOMAIN_SIZE - 1);
        snapshot[i][MAX_DOMAIN_SIZE - 1] = '\0';
    }
    g_mutex_unlock(&g_state_mutex);

    for (int i = 0; i < n; i++) {
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        GtkWidget *label = gtk_label_new(snapshot[i]);
        gtk_label_set_xalign(GTK_LABEL(label), 0.0);
        gtk_widget_set_hexpand(label, TRUE);
        GtkWidget *remove_btn = gtk_button_new_with_label("삭제");

        RowCtx *rctx = g_new(RowCtx, 1);
        rctx->ctx = ctx;
        strncpy(rctx->domain, snapshot[i], MAX_DOMAIN_SIZE - 1);
        rctx->domain[MAX_DOMAIN_SIZE - 1] = '\0';
        g_signal_connect_data(remove_btn, "clicked", G_CALLBACK(on_remove_domain_clicked), rctx, (GClosureNotify)g_free, 0);

        gtk_box_append(GTK_BOX(row), label);
        gtk_box_append(GTK_BOX(row), remove_btn);
        gtk_list_box_append(ctx->listbox, row);
    }

    g_free(snapshot);
}

static GtkWidget* build_domain_list_section(const char *title, DomainListStruct *list, const char *path) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget *title_label = gtk_label_new(title);
    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *entry = gtk_entry_new();
    GtkWidget *add_btn = gtk_button_new_with_label("추가");
    GtkWidget *listbox = gtk_list_box_new();
    GtkWidget *scroll = gtk_scrolled_window_new();

    gtk_widget_set_hexpand(vbox, TRUE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "example.com");
    gtk_widget_set_hexpand(entry, TRUE);
    gtk_box_append(GTK_BOX(hbox), entry);
    gtk_box_append(GTK_BOX(hbox), add_btn);

    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_widget_set_size_request(scroll, -1, 250);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), listbox);

    gtk_box_append(GTK_BOX(vbox), title_label);
    gtk_box_append(GTK_BOX(vbox), hbox);
    gtk_box_append(GTK_BOX(vbox), scroll);

    ListCtx *ctx = g_new(ListCtx, 1);
    ctx->list = list;
    ctx->path = path;
    ctx->listbox = GTK_LIST_BOX(listbox);

    AddCtx *actx = g_new(AddCtx, 1);
    actx->ctx = ctx;
    actx->entry = GTK_ENTRY(entry);
    g_signal_connect_data(add_btn, "clicked", G_CALLBACK(on_add_domain_clicked), actx, (GClosureNotify)g_free, 0);

    refresh_listbox(ctx);

    return vbox;
}

static GtkWidget* build_list_page() {
    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 30);
    gtk_box_append(GTK_BOX(hbox), build_domain_list_section("블랙리스트 (차단)", &g_blacklist, BLACKLIST_PATH));
    gtk_box_append(GTK_BOX(hbox), build_domain_list_section("화이트리스트 (허용)", &g_whitelist, WHITELIST_PATH));
    return hbox;
}

// Settings editor ------------------------------------------------------------

static gboolean on_filter_enabled_toggled(GtkSwitch *sw, gboolean state, gpointer user_data) {
    (void)sw;
    (void)user_data;
    g_mutex_lock(&g_state_mutex);
    g_settings.enabled = state ? 1 : 0;
    settings_save(SETTINGS_PATH, &g_settings);
    g_mutex_unlock(&g_state_mutex);
    return FALSE; // let GTK apply the new state to the switch itself
}

static void on_save_upstream_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    GtkEntry *entry = GTK_ENTRY(user_data);
    const char *text = gtk_editable_get_text(GTK_EDITABLE(entry));

    g_mutex_lock(&g_state_mutex);
    ErrorEnum err = settings_set_upstream(&g_settings, text);
    if (err == ERR_OK) settings_save(SETTINGS_PATH, &g_settings);
    g_mutex_unlock(&g_state_mutex);

    if (err == ERR_OK) {
        gtk_widget_remove_css_class(GTK_WIDGET(entry), "error");
    } else {
        gtk_widget_add_css_class(GTK_WIDGET(entry), "error");
    }
}

static GtkWidget* build_settings_page() {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 20);

    GtkWidget *enabled_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 20);
    GtkWidget *enabled_label = gtk_label_new("필터링 사용");
    gtk_widget_set_margin_start(enabled_label, 20);
    GtkWidget *enabled_switch = gtk_switch_new();

    char upstream_buf[22];
    g_mutex_lock(&g_state_mutex);
    gtk_switch_set_active(GTK_SWITCH(enabled_switch), g_settings.enabled);
    ip_format(&g_settings.upstream.ip.ipv4, upstream_buf);
    g_mutex_unlock(&g_state_mutex);

    gtk_box_append(GTK_BOX(enabled_hbox), enabled_label);
    gtk_box_append(GTK_BOX(enabled_hbox), enabled_switch);
    g_signal_connect(enabled_switch, "state-set", G_CALLBACK(on_filter_enabled_toggled), NULL);

    GtkWidget *upstream_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 20);
    GtkWidget *upstream_label = gtk_label_new("상위 DNS 서버");
    gtk_widget_set_margin_start(upstream_label, 30);
    GtkWidget *upstream_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(upstream_entry), upstream_buf);
    GtkWidget *save_btn = gtk_button_new_with_label("저장");
    g_signal_connect(save_btn, "clicked", G_CALLBACK(on_save_upstream_clicked), upstream_entry);

    gtk_box_append(GTK_BOX(upstream_hbox), upstream_label);
    gtk_box_append(GTK_BOX(upstream_hbox), upstream_entry);
    gtk_box_append(GTK_BOX(upstream_hbox), save_btn);

    gtk_box_append(GTK_BOX(vbox), enabled_hbox);
    gtk_box_append(GTK_BOX(vbox), upstream_hbox);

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
    gtk_stack_add_titled(GTK_STACK(stack), build_list_page(), "list", "Whitelist/Blacklist");
    gtk_stack_add_titled(GTK_STACK(stack), build_settings_page(), "settings", "Settings");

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
    GtkCssProvider *css_provider = gtk_css_provider_new();
    gtk_css_provider_load_from_path(css_provider, "GUI/gtk-style.css");
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css_provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css_provider);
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