#include <stdio.h>
#include <stdlib.h>
#include <gtk/gtk.h>
#include "DNS/dns_server.h"
#include "app_state.h"
#include "domain_list.h"
#include "settings.h"
#include "ip_domain.h"
#include "record_log.h"

// dns_server() loops forever, so run it on a background thread
// instead of blocking the GTK main loop.
static gpointer dns_thread(gpointer data) {
    (void)data;
    dns_server();
    return NULL;
}

// ---------------------------------------------------------------------
// Blacklist / whitelist tab: add/remove domains, backed by list_add,
// list_remove and list_save so every change is persisted immediately.
// ---------------------------------------------------------------------

typedef struct {
    GtkWidget *list_box;
    GtkWidget *entry;
    GtkWidget *status_label;
    DomainListStruct *list;
    const char *path;
} ListTabData;

static void refresh_list_box(ListTabData *data) {
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(data->list_box)) != NULL) {
        gtk_list_box_remove(GTK_LIST_BOX(data->list_box), child);
    }

    g_mutex_lock(&g_state_mutex);
    for (int i = 0; i < data->list->length; i++) {
        GtkWidget *row = gtk_label_new(data->list->domains[i]);
        gtk_widget_set_halign(row, GTK_ALIGN_START);
        gtk_list_box_append(GTK_LIST_BOX(data->list_box), row);
    }
    g_mutex_unlock(&g_state_mutex);
}

static void on_add_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    ListTabData *data = user_data;
    const char *text = gtk_editable_get_text(GTK_EDITABLE(data->entry));

    g_mutex_lock(&g_state_mutex);
    ErrorEnum err = list_add(data->list, text);
    if (err == ERR_OK) list_save(data->list, data->path);
    g_mutex_unlock(&g_state_mutex);

    if (err == ERR_OK) {
        gtk_editable_set_text(GTK_EDITABLE(data->entry), "");
        gtk_label_set_text(GTK_LABEL(data->status_label), "");
        refresh_list_box(data);
    } else if (err == ERR_DUPLICATE) {
        gtk_label_set_text(GTK_LABEL(data->status_label), "이미 목록에 있습니다.");
    } else {
        gtk_label_set_text(GTK_LABEL(data->status_label), "형식이 올바르지 않은 도메인/URL입니다.");
    }
}

static void on_remove_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    ListTabData *data = user_data;
    GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(data->list_box));
    if (row == NULL) return;

    GtkWidget *label = gtk_list_box_row_get_child(row);
    const char *domain = gtk_label_get_text(GTK_LABEL(label));

    g_mutex_lock(&g_state_mutex);
    ErrorEnum err = list_remove(data->list, domain);
    if (err == ERR_OK) list_save(data->list, data->path);
    g_mutex_unlock(&g_state_mutex);

    if (err == ERR_OK) {
        gtk_label_set_text(GTK_LABEL(data->status_label), "");
        refresh_list_box(data);
    }
}

static GtkWidget *build_list_tab(DomainListStruct *list, const char *path) {
    ListTabData *data = g_new(ListTabData, 1);
    data->list = list;
    data->path = path;

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_start(vbox, 8);
    gtk_widget_set_margin_end(vbox, 8);
    gtk_widget_set_margin_top(vbox, 8);
    gtk_widget_set_margin_bottom(vbox, 8);

    GtkWidget *add_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    data->entry = gtk_entry_new();
    gtk_widget_set_hexpand(data->entry, TRUE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(data->entry), "example.com 또는 URL");
    GtkWidget *add_button = gtk_button_new_with_label("추가");
    gtk_box_append(GTK_BOX(add_row), data->entry);
    gtk_box_append(GTK_BOX(add_row), add_button);
    gtk_box_append(GTK_BOX(vbox), add_row);

    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scroll, TRUE);
    data->list_box = gtk_list_box_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), data->list_box);
    gtk_box_append(GTK_BOX(vbox), scroll);

    GtkWidget *bottom_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *remove_button = gtk_button_new_with_label("선택 삭제");
    data->status_label = gtk_label_new("");
    gtk_box_append(GTK_BOX(bottom_row), remove_button);
    gtk_box_append(GTK_BOX(bottom_row), data->status_label);
    gtk_box_append(GTK_BOX(vbox), bottom_row);

    g_signal_connect(add_button, "clicked", G_CALLBACK(on_add_clicked), data);
    g_signal_connect(remove_button, "clicked", G_CALLBACK(on_remove_clicked), data);

    refresh_list_box(data);
    return vbox;
}

// ---------------------------------------------------------------------
// Settings tab: upstream/local address and the filtering on/off switch.
// ---------------------------------------------------------------------

typedef struct {
    GtkWidget *upstream_entry;
    GtkWidget *local_entry;
    GtkWidget *enabled_check;
    GtkWidget *status_label;
} SettingsTabData;

static void on_settings_save_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    SettingsTabData *data = user_data;
    const char *upstream_text = gtk_editable_get_text(GTK_EDITABLE(data->upstream_entry));
    const char *local_text    = gtk_editable_get_text(GTK_EDITABLE(data->local_entry));

    IPStruct upstream_ip, local_ip;
    if (ip_parse(upstream_text, &upstream_ip) != ERR_OK || ip_parse(local_text, &local_ip) != ERR_OK) {
        gtk_label_set_text(GTK_LABEL(data->status_label), "IP 형식이 올바르지 않습니다 (예: 8.8.8.8:53).");
        return;
    }

    g_mutex_lock(&g_state_mutex);
    g_settings.upstream = upstream_ip;
    g_settings.local    = local_ip;
    g_settings.enabled  = gtk_check_button_get_active(GTK_CHECK_BUTTON(data->enabled_check));
    settings_save(SETTINGS_PATH, &g_settings);
    g_mutex_unlock(&g_state_mutex);

    gtk_label_set_text(GTK_LABEL(data->status_label),
                        "저장되었습니다. (로컬 주소 변경은 프로그램을 재시작해야 적용됩니다.)");
}

static GtkWidget *build_settings_tab(void) {
    SettingsTabData *data = g_new(SettingsTabData, 1);
    char buf[32];

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 6);
    gtk_widget_set_margin_start(grid, 8);
    gtk_widget_set_margin_end(grid, 8);
    gtk_widget_set_margin_top(grid, 8);
    gtk_widget_set_margin_bottom(grid, 8);

    GtkWidget *upstream_label = gtk_label_new("기존 DNS 서버 (upstream):");
    gtk_widget_set_halign(upstream_label, GTK_ALIGN_START);
    data->upstream_entry = gtk_entry_new();
    gtk_widget_set_hexpand(data->upstream_entry, TRUE);

    GtkWidget *local_label = gtk_label_new("로컬 서버 주소 (local):");
    gtk_widget_set_halign(local_label, GTK_ALIGN_START);
    data->local_entry = gtk_entry_new();

    g_mutex_lock(&g_state_mutex);
    ip_format(&g_settings.upstream.ip.ipv4, buf);
    gtk_editable_set_text(GTK_EDITABLE(data->upstream_entry), buf);
    ip_format(&g_settings.local.ip.ipv4, buf);
    gtk_editable_set_text(GTK_EDITABLE(data->local_entry), buf);
    data->enabled_check = gtk_check_button_new_with_label("광고/추적 도메인 차단 활성화");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(data->enabled_check), g_settings.enabled);
    g_mutex_unlock(&g_state_mutex);

    GtkWidget *save_button = gtk_button_new_with_label("저장");
    data->status_label = gtk_label_new("");
    gtk_widget_set_halign(data->status_label, GTK_ALIGN_START);

    gtk_grid_attach(GTK_GRID(grid), upstream_label,       0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), data->upstream_entry, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), local_label,          0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), data->local_entry,    1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), data->enabled_check,  0, 2, 2, 1);
    gtk_grid_attach(GTK_GRID(grid), save_button,          0, 3, 2, 1);
    gtk_grid_attach(GTK_GRID(grid), data->status_label,   0, 4, 2, 1);

    g_signal_connect(save_button, "clicked", G_CALLBACK(on_settings_save_clicked), data);

    return grid;
}

// ---------------------------------------------------------------------
// Log tab: drains g_log_queue (filled by the DNS server thread) into a
// read-only text view every 500ms.
// ---------------------------------------------------------------------

static gboolean poll_log_queue(gpointer user_data) {
    GtkTextView *view = user_data;
    GtkTextBuffer *buf = gtk_text_view_get_buffer(view);

    LogRecord *rec;
    while ((rec = g_async_queue_try_pop(g_log_queue)) != NULL) {
        GtkTextIter end;
        gtk_text_buffer_get_end_iter(buf, &end);
        char line[MAX_DOMAIN_SIZE + 32];
        snprintf(line, sizeof(line), "[%s] %s\n", rec->blocked ? "차단" : "허용", rec->domain);
        gtk_text_buffer_insert(buf, &end, line, -1);
        g_free(rec);
    }
    return G_SOURCE_CONTINUE;
}

static GtkWidget *build_log_tab(void) {
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scroll, TRUE);

    GtkWidget *view = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(view), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(view), TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), view);

    g_timeout_add(500, poll_log_queue, view);

    return scroll;
}

// ---------------------------------------------------------------------

static void on_window_destroy(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    (void)user_data;
    app_state_save_and_free();
}

static void activate(GtkApplication *app) {
    GtkWidget *window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "Do Not Service - 로컬 DNS 광고 차단기");
    gtk_window_set_default_size(GTK_WINDOW(window), 480, 360);

    GtkWidget *notebook = gtk_notebook_new();
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), build_settings_tab(), gtk_label_new("설정"));
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), build_list_tab(&g_blacklist, BLACKLIST_PATH), gtk_label_new("블랙리스트"));
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), build_list_tab(&g_whitelist, WHITELIST_PATH), gtk_label_new("화이트리스트"));
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), build_log_tab(), gtk_label_new("접속 기록"));

    gtk_window_set_child(GTK_WINDOW(window), notebook);
    g_signal_connect(window, "destroy", G_CALLBACK(on_window_destroy), NULL);

    gtk_window_present(GTK_WINDOW(window));
}

int main(int argc, char **argv) {
    // Must run before the DNS thread or any GUI widget touches
    // g_settings/g_blacklist/g_whitelist.
    app_state_init();

    GtkApplication *app = gtk_application_new("org.example.donotservice", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);

    GThread *thread = g_thread_new("dns-server", dns_thread, NULL);
    g_thread_unref(thread); // let it run detached

    int status = g_application_run(G_APPLICATION(app), argc, argv);

    g_object_unref(app);
    return status;
}
