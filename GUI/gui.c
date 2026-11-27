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
#include "../Log/record_log.h"
#include "../DNS/system_dns.h"

// Destroy-notify for g_signal_connect_data: GTK calls it with
// (data, closure), so it needs this exact signature (casting g_free to
// GClosureNotify works in practice but -Wextra warns about it).
static void free_ctx(gpointer data, GClosure *closure) {
    (void)closure;
    g_free(data);
}

static void set_status(GtkLabel *label, const char *text, const char *css_class) {
    gtk_label_set_text(label, text);
    gtk_widget_remove_css_class(GTK_WIDGET(label), "success");
    gtk_widget_remove_css_class(GTK_WIDGET(label), "error");
    gtk_widget_remove_css_class(GTK_WIDGET(label), "dim-label");
    if (css_class) gtk_widget_add_css_class(GTK_WIDGET(label), css_class);
}

// DNS switch -----------------------------------------------------------------
//
// Switch on:  start the DNS server, then point Windows' DNS at it.
// Switch off: point Windows' DNS back, then stop the server.
// Closing the app also points Windows' DNS back (see on_app_shutdown).
//
// Changing Windows' DNS runs a PowerShell command as administrator, which
// shows a UAC prompt and can take a while, so it runs on a worker thread
// (GTask) and the switch is greyed out until it finishes.

static void on_dns_switch_toggled(GObject *object, GParamSpec *pspec, gpointer user_data);

typedef enum { DNS_OP_APPLY, DNS_OP_RESET } DnsOpKind;

typedef struct {
    DnsOpKind kind;
    char *cmd;
} DnsOpData;

static struct {
    GtkSwitch *sw;
    GtkLabel *status;
    bool ipv6;
} dns_ui;

static gint dns_op_running = 0; // set while a worker is changing Windows' DNS

static void dns_op_data_free(gpointer data) {
    DnsOpData *d = data;
    g_free(d->cmd);
    g_free(d);
}

// Copy of the configured command (or the default if it's empty), exactly as
// stored -- used to fill the Settings fields.
static char *dns_command_raw(DnsOpKind kind) {
    g_mutex_lock(&g_state_mutex);
    const char *cmd = (kind == DNS_OP_APPLY) ? g_settings.dns_apply_cmd : g_settings.dns_reset_cmd;
    if (cmd[0] == '\0') cmd = (kind == DNS_OP_APPLY) ? DEFAULT_DNS_APPLY_CMD : DEFAULT_DNS_RESET_CMD;
    char *copy = g_strdup(cmd);
    g_mutex_unlock(&g_state_mutex);
    return copy;
}

// The command to actually run: like dns_command_raw, but with {servers}
// replaced according to the IPv6 setting.
static char *dns_command(DnsOpKind kind) {
    char *raw = dns_command_raw(kind);

    g_mutex_lock(&g_state_mutex);
    bool ipv6 = g_settings.ipv6_enabled != 0;
    g_mutex_unlock(&g_state_mutex);

    GString *cmd = g_string_new(raw);
    g_free(raw);
    g_string_replace(cmd, DNS_SERVERS_PLACEHOLDER, ipv6 ? "'127.0.0.1','::1'" : "'127.0.0.1'", 0);
    return g_string_free(cmd, FALSE);
}

// Moves the switch without running on_dns_switch_toggled again.
static void set_switch_silently(gboolean active) {
    if (dns_ui.sw == NULL) return;
    g_signal_handlers_block_by_func(dns_ui.sw, on_dns_switch_toggled, dns_ui.status);
    gtk_switch_set_active(dns_ui.sw, active);
    g_signal_handlers_unblock_by_func(dns_ui.sw, on_dns_switch_toggled, dns_ui.status);
}

static void show_running_status(void) {
    set_status(dns_ui.status,
               dns_ui.ipv6 ? "Running on 127.0.0.1:53 and [::1]:53 · Windows DNS → 127.0.0.1"
                           : "Running on 127.0.0.1:53 · Windows DNS → 127.0.0.1",
               "success");
}

static void dns_op_worker(GTask *task, gpointer source, gpointer task_data, GCancellable *cancellable) {
    (void)source;
    (void)cancellable;
    DnsOpData *d = task_data;
    ErrorEnum err = (d->kind == DNS_OP_APPLY) ? system_dns_apply(d->cmd) : system_dns_reset(d->cmd);
    g_atomic_int_set(&dns_op_running, 0);
    g_task_return_int(task, err);
}

// Runs on the GTK thread once the worker is done.
static void on_dns_op_done(GObject *source, GAsyncResult *result, gpointer user_data) {
    (void)source;
    DnsOpKind kind = (DnsOpKind)GPOINTER_TO_INT(user_data);
    ErrorEnum err = (ErrorEnum)g_task_propagate_int(G_TASK(result), NULL);
    if (dns_ui.sw == NULL) return; // window already closed
    gtk_widget_set_sensitive(GTK_WIDGET(dns_ui.sw), TRUE);

    if (kind == DNS_OP_APPLY) {
        if (err == ERR_OK) {
            show_running_status();
        } else {
            // Couldn't point Windows at us (e.g. UAC denied): undo the start.
            print_error(err);
            dns_server_stop(ERR_OK);
            set_switch_silently(FALSE);
            set_status(dns_ui.status, error_message(err), "error");
        }
    } else {
        if (err == ERR_OK) {
            ErrorEnum stop_err = dns_server_stop(ERR_OK);
            if (stop_err != ERR_OK) print_error(stop_err);
            set_status(dns_ui.status, "Stopped", "dim-label");
        } else {
            // Windows still points at 127.0.0.1; stopping the server now
            // would break the internet, so keep it running.
            print_error(err);
            set_switch_silently(TRUE);
            char *msg = g_strdup_printf("%s — Windows DNS가 아직 127.0.0.1이라 서버를 계속 실행합니다", error_message(err));
            set_status(dns_ui.status, msg, "error");
            g_free(msg);
        }
    }
}

static void run_dns_op_async(DnsOpKind kind) {
    DnsOpData *d = g_new(DnsOpData, 1);
    d->kind = kind;
    d->cmd = dns_command(kind);

    gtk_widget_set_sensitive(GTK_WIDGET(dns_ui.sw), FALSE);
    g_atomic_int_set(&dns_op_running, 1);

    GTask *task = g_task_new(NULL, NULL, on_dns_op_done, GINT_TO_POINTER(kind));
    g_task_set_task_data(task, d, dns_op_data_free);
    g_task_run_in_thread(task, dns_op_worker);
    g_object_unref(task);
}

static void on_dns_switch_toggled(GObject *object, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    (void)user_data;
    GtkSwitch *sw = GTK_SWITCH(object);

    if (gtk_switch_get_active(sw)) {
        g_mutex_lock(&g_state_mutex);
        dns_ui.ipv6 = g_settings.ipv6_enabled != 0;
        g_mutex_unlock(&g_state_mutex);

        ErrorEnum err = dns_server_start(dns_ui.ipv6);
        if (err != ERR_OK) {
            print_error(err);
            set_switch_silently(FALSE);
            set_status(dns_ui.status, error_message(err), "error");
            return;
        }
        set_status(dns_ui.status, "Windows DNS를 127.0.0.1로 바꾸는 중… (관리자 권한 요청)", "dim-label");
        run_dns_op_async(DNS_OP_APPLY);
    }
    else if (system_dns_is_applied()) {
        set_status(dns_ui.status, "Windows DNS를 원래대로 되돌리는 중… (관리자 권한 요청)", "dim-label");
        run_dns_op_async(DNS_OP_RESET);
    }
    else {
        ErrorEnum err = dns_server_stop(ERR_OK);
        if (err != ERR_OK) print_error(err);
        set_status(dns_ui.status, "Stopped", "dim-label");
    }
}

static void on_dns_switch_destroy(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    (void)user_data;
    dns_ui.sw = NULL;
    dns_ui.status = NULL;
}

// GtkApplication "shutdown": the window is gone and the app is about to
// exit. If Windows still points at 127.0.0.1, point it back now (UAC prompt);
// main() stops the DNS server afterwards.
static void on_app_shutdown(GApplication *app, gpointer user_data) {
    (void)app;
    (void)user_data;
    // A switch change may still be running on its worker; let it finish so
    // we know whether Windows was actually changed.
    for (int i = 0; i < 700 && g_atomic_int_get(&dns_op_running); i++) g_usleep(100 * 1000);

    if (system_dns_is_applied()) {
        char *cmd = dns_command(DNS_OP_RESET);
        ErrorEnum err = system_dns_reset(cmd);
        g_free(cmd);
        if (err != ERR_OK) {
            print_error(err);
            printf("Windows DNS가 아직 127.0.0.1입니다. readme 8번 명령으로 되돌려 주세요.\n");
            fflush(stdout);
        }
    }
}

static GtkWidget* build_dns_elements() {
    GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 30);
    GtkWidget* hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 20);
    GtkWidget* dns_switch = gtk_switch_new();
    GtkWidget* dns_switch_label = gtk_label_new("DNS Server Activate");
    GtkWidget* status_label = gtk_label_new("Stopped");
    GtkWidget* hint_label = gtk_label_new("켜면 Windows DNS가 127.0.0.1로 바뀜\n끄거나 앱 닫으면 원래대로 복구 (관리자 권한 필요)");
    gtk_widget_add_css_class(dns_switch_label, "title-2");
    gtk_widget_add_css_class(dns_switch, "big-switch");
    gtk_widget_add_css_class(status_label, "title-4");
    gtk_widget_add_css_class(status_label, "dim-label");
    gtk_widget_add_css_class(hint_label, "dim-label");
    gtk_widget_set_valign(dns_switch, GTK_ALIGN_CENTER);
    dns_ui.sw = GTK_SWITCH(dns_switch);
    dns_ui.status = GTK_LABEL(status_label);
    g_signal_connect(dns_switch, "notify::active", G_CALLBACK(on_dns_switch_toggled), status_label);
    g_signal_connect(dns_switch, "destroy", G_CALLBACK(on_dns_switch_destroy), NULL);

    gtk_widget_set_margin_top(vbox, 60);
    gtk_box_append(GTK_BOX(vbox), hbox);
    gtk_box_append(GTK_BOX(vbox), status_label);
    gtk_box_append(GTK_BOX(vbox), hint_label);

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
    GtkLabel *error_label;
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

// Used for both the "추가" button ("clicked") and pressing Enter in the
// entry ("activate"); both signals pass (widget, user_data).
static void on_add_domain(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    AddCtx *actx = (AddCtx *)user_data;
    const char *text = gtk_editable_get_text(GTK_EDITABLE(actx->entry));
    if (text == NULL || text[0] == '\0') return;

    g_mutex_lock(&g_state_mutex);
    ErrorEnum err = list_add(actx->ctx->list, text);
    if (err == ERR_OK) list_save(actx->ctx->list, actx->ctx->path);
    g_mutex_unlock(&g_state_mutex);

    if (err != ERR_OK) {
        const char *msg = (err == ERR_INVALID_FORMAT) ? "올바른 도메인이 아닙니다 (예: example.com)" : error_message(err);
        gtk_label_set_text(actx->error_label, msg);
        gtk_widget_set_visible(GTK_WIDGET(actx->error_label), TRUE);
        gtk_widget_add_css_class(GTK_WIDGET(actx->entry), "error");
        return;
    }
    gtk_widget_set_visible(GTK_WIDGET(actx->error_label), FALSE);
    gtk_widget_remove_css_class(GTK_WIDGET(actx->entry), "error");
    gtk_editable_set_text(GTK_EDITABLE(actx->entry), "");
    refresh_listbox(actx->ctx);
}

static void refresh_listbox(ListCtx *ctx) {
    // Remove rows only (not via get_first_child, which would also hit the
    // list box's "비어 있음" placeholder widget).
    GtkListBoxRow *row_widget;
    while ((row_widget = gtk_list_box_get_row_at_index(ctx->listbox, 0)) != NULL) {
        gtk_list_box_remove(ctx->listbox, GTK_WIDGET(row_widget));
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
        g_signal_connect_data(remove_btn, "clicked", G_CALLBACK(on_remove_domain_clicked), rctx, free_ctx, 0);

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

    GtkWidget *error_label = gtk_label_new("");
    gtk_widget_add_css_class(error_label, "error");
    gtk_label_set_xalign(GTK_LABEL(error_label), 0.0);
    gtk_widget_set_visible(error_label, FALSE); // only shown after a failed add

    gtk_list_box_set_placeholder(GTK_LIST_BOX(listbox), gtk_label_new("비어 있음"));

    gtk_box_append(GTK_BOX(vbox), title_label);
    gtk_box_append(GTK_BOX(vbox), hbox);
    gtk_box_append(GTK_BOX(vbox), error_label);
    gtk_box_append(GTK_BOX(vbox), scroll);

    ListCtx *ctx = g_new(ListCtx, 1);
    ctx->list = list;
    ctx->path = path;
    ctx->listbox = GTK_LIST_BOX(listbox);

    AddCtx *actx = g_new(AddCtx, 1);
    actx->ctx = ctx;
    actx->entry = GTK_ENTRY(entry);
    actx->error_label = GTK_LABEL(error_label);
    // actx is freed with the button; the entry's handler shares it without
    // its own free (both widgets are destroyed together with the page).
    g_signal_connect_data(add_btn, "clicked", G_CALLBACK(on_add_domain), actx, free_ctx, 0);
    g_signal_connect(entry, "activate", G_CALLBACK(on_add_domain), actx);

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

static gboolean on_ipv6_enabled_toggled(GtkSwitch *sw, gboolean state, gpointer user_data) {
    (void)sw;
    (void)user_data;
    g_mutex_lock(&g_state_mutex);
    g_settings.ipv6_enabled = state ? 1 : 0;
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

// Windows DNS change/restore commands ---------------------------------------

typedef struct {
    DnsOpKind kind;
    GtkEntry *entry;
} CmdCtx;

static void save_dns_command(CmdCtx *cctx, const char *text) {
    g_mutex_lock(&g_state_mutex);
    ErrorEnum err = (cctx->kind == DNS_OP_APPLY) ? settings_set_dns_apply_cmd(&g_settings, text)
                                                 : settings_set_dns_reset_cmd(&g_settings, text);
    if (err == ERR_OK) settings_save(SETTINGS_PATH, &g_settings);
    // Show what's actually stored (an empty field becomes the default).
    char *stored = g_strdup((cctx->kind == DNS_OP_APPLY) ? g_settings.dns_apply_cmd : g_settings.dns_reset_cmd);
    g_mutex_unlock(&g_state_mutex);

    if (err == ERR_OK) {
        gtk_editable_set_text(GTK_EDITABLE(cctx->entry), stored);
        gtk_widget_remove_css_class(GTK_WIDGET(cctx->entry), "error");
    } else {
        gtk_widget_add_css_class(GTK_WIDGET(cctx->entry), "error"); // too long
    }
    g_free(stored);
}

static void on_save_dns_cmd_clicked(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    CmdCtx *cctx = user_data;
    save_dns_command(cctx, gtk_editable_get_text(GTK_EDITABLE(cctx->entry)));
}

static void on_default_dns_cmd_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    save_dns_command((CmdCtx *)user_data, ""); // empty = default
}

static GtkWidget* build_dns_command_row(const char *title, DnsOpKind kind) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_start(box, 20);
    gtk_widget_set_margin_end(box, 20);

    GtkWidget *label = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *entry = gtk_entry_new();
    gtk_widget_set_hexpand(entry, TRUE);
    gtk_widget_add_css_class(entry, "monospace");
    GtkWidget *save_btn = gtk_button_new_with_label("저장");
    GtkWidget *default_btn = gtk_button_new_with_label("기본값");

    char *cmd = dns_command_raw(kind); // show {servers} as-is, not filled in
    gtk_editable_set_text(GTK_EDITABLE(entry), cmd);
    g_free(cmd);

    CmdCtx *cctx = g_new(CmdCtx, 1);
    cctx->kind = kind;
    cctx->entry = GTK_ENTRY(entry);
    g_signal_connect_data(save_btn, "clicked", G_CALLBACK(on_save_dns_cmd_clicked), cctx, free_ctx, 0);
    g_signal_connect(entry, "activate", G_CALLBACK(on_save_dns_cmd_clicked), cctx);
    g_signal_connect(default_btn, "clicked", G_CALLBACK(on_default_dns_cmd_clicked), cctx);

    gtk_box_append(GTK_BOX(row), entry);
    gtk_box_append(GTK_BOX(row), save_btn);
    gtk_box_append(GTK_BOX(row), default_btn);
    gtk_box_append(GTK_BOX(box), label);
    gtk_box_append(GTK_BOX(box), row);
    return box;
}

static GtkWidget* build_settings_page() {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 20);

    GtkWidget *enabled_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 20);
    GtkWidget *enabled_label = gtk_label_new("필터링 사용");
    gtk_widget_set_margin_start(enabled_label, 20);
    GtkWidget *enabled_switch = gtk_switch_new();

    GtkWidget *ipv6_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 20);
    GtkWidget *ipv6_label = gtk_label_new("IPv6 사용 (::1)");
    gtk_widget_set_margin_start(ipv6_label, 20);
    GtkWidget *ipv6_switch = gtk_switch_new();
    gtk_widget_set_valign(ipv6_switch, GTK_ALIGN_CENTER);
    GtkWidget *ipv6_hint = gtk_label_new("DNS 서버를 다시 켜면 적용됩니다");
    gtk_widget_add_css_class(ipv6_hint, "dim-label");

    char upstream_buf[22];
    g_mutex_lock(&g_state_mutex);
    gtk_switch_set_active(GTK_SWITCH(enabled_switch), g_settings.enabled);
    gtk_switch_set_active(GTK_SWITCH(ipv6_switch), g_settings.ipv6_enabled);
    ip_format(&g_settings.upstream.ip.ipv4, upstream_buf);
    g_mutex_unlock(&g_state_mutex);

    gtk_box_append(GTK_BOX(enabled_hbox), enabled_label);
    gtk_box_append(GTK_BOX(enabled_hbox), enabled_switch);
    g_signal_connect(enabled_switch, "state-set", G_CALLBACK(on_filter_enabled_toggled), NULL);

    gtk_box_append(GTK_BOX(ipv6_hbox), ipv6_label);
    gtk_box_append(GTK_BOX(ipv6_hbox), ipv6_switch);
    gtk_box_append(GTK_BOX(ipv6_hbox), ipv6_hint);
    // Connected after set_active above, so loading the saved value doesn't
    // trigger a pointless save.
    g_signal_connect(ipv6_switch, "state-set", G_CALLBACK(on_ipv6_enabled_toggled), NULL);

    GtkWidget *upstream_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 20);
    GtkWidget *upstream_label = gtk_label_new("상위 DNS 서버");
    gtk_widget_set_margin_start(upstream_label, 30);
    GtkWidget *upstream_entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(upstream_entry), upstream_buf);
    GtkWidget *save_btn = gtk_button_new_with_label("저장");
    g_signal_connect(save_btn, "clicked", G_CALLBACK(on_save_upstream_clicked), upstream_entry);
    GtkWidget *upstream_hint = gtk_label_new("DNS 서버를 다시 켜면 적용됩니다");
    gtk_widget_add_css_class(upstream_hint, "dim-label");

    gtk_box_append(GTK_BOX(upstream_hbox), upstream_label);
    gtk_box_append(GTK_BOX(upstream_hbox), upstream_entry);
    gtk_box_append(GTK_BOX(upstream_hbox), save_btn);
    gtk_box_append(GTK_BOX(upstream_hbox), upstream_hint);

    GtkWidget *cmd_hint = gtk_label_new("DNS 스위치를 켜고 끌 때 관리자 권한 PowerShell로 실행됩니다. {servers}는 IPv6 설정에 따라 '127.0.0.1','::1' 또는 '127.0.0.1'로 바뀝니다. 비워 두고 저장하면 기본값이 됩니다.");
    gtk_widget_add_css_class(cmd_hint, "dim-label");
    gtk_label_set_xalign(GTK_LABEL(cmd_hint), 0.0);
    gtk_label_set_wrap(GTK_LABEL(cmd_hint), TRUE);
    gtk_widget_set_margin_start(cmd_hint, 20);

    gtk_box_append(GTK_BOX(vbox), enabled_hbox);
    gtk_box_append(GTK_BOX(vbox), ipv6_hbox);
    gtk_box_append(GTK_BOX(vbox), upstream_hbox);
    gtk_box_append(GTK_BOX(vbox), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    gtk_box_append(GTK_BOX(vbox), build_dns_command_row("Windows DNS 변경 명령 (스위치 켤 때)", DNS_OP_APPLY));
    gtk_box_append(GTK_BOX(vbox), build_dns_command_row("Windows DNS 복원 명령 (스위치 끌 때 / 앱 종료 시)", DNS_OP_RESET));
    gtk_box_append(GTK_BOX(vbox), cmd_hint);

    return vbox;
}

// Query log ------------------------------------------------------------------
//
// The DNS thread pushes a LogRecord per query onto g_log_queue
// (Log/record_log.h). A timer on the GTK thread pops them and adds rows, so
// widgets are only ever touched from the GTK thread. Draining also frees the
// records, which would otherwise pile up in memory.

#define MAX_LOG_ROWS 500

static struct {
    GtkListBox *listbox;
    GtkLabel *counter;
    guint timer_id;
    int rows;
    long total;
    long blocked;
} log_view;

// When the window closes, the log widgets are destroyed but the timer would
// keep firing and touch freed widgets; stop it here.
static void on_log_listbox_destroy(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    (void)user_data;
    if (log_view.timer_id) g_source_remove(log_view.timer_id);
    log_view.timer_id = 0;
    log_view.listbox = NULL;
    log_view.counter = NULL;
}

static void update_log_counter(void) {
    if (log_view.counter == NULL) return;
    char buf[96];
    g_snprintf(buf, sizeof(buf), "전체 %ld건 · 차단 %ld건", log_view.total, log_view.blocked);
    gtk_label_set_text(log_view.counter, buf);
}

static gboolean drain_log(gpointer user_data) {
    (void)user_data;
    if (g_log_queue == NULL || log_view.listbox == NULL) return G_SOURCE_CONTINUE;

    LogRecord *rec;
    int handled = 0;
    // Cap per tick so a burst of queries can't freeze the window.
    while (handled < 200 && (rec = g_async_queue_try_pop(g_log_queue)) != NULL) {
        handled++;
        log_view.total++;
        if (rec->blocked) log_view.blocked++;

        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
        GtkWidget *status = gtk_label_new(rec->blocked ? "차단" : "허용");
        gtk_widget_add_css_class(status, rec->blocked ? "error" : "success");
        gtk_widget_set_size_request(status, 40, -1);
        GtkWidget *domain = gtk_label_new(rec->domain);
        gtk_widget_add_css_class(domain, "monospace");
        gtk_label_set_xalign(GTK_LABEL(domain), 0.0);
        gtk_label_set_ellipsize(GTK_LABEL(domain), PANGO_ELLIPSIZE_END);
        gtk_widget_set_hexpand(domain, TRUE);
        gtk_box_append(GTK_BOX(row), status);
        gtk_box_append(GTK_BOX(row), domain);

        gtk_list_box_prepend(log_view.listbox, row); // newest on top
        log_view.rows++;
        if (log_view.rows > MAX_LOG_ROWS) {
            GtkListBoxRow *oldest = gtk_list_box_get_row_at_index(log_view.listbox, log_view.rows - 1);
            if (oldest) gtk_list_box_remove(log_view.listbox, GTK_WIDGET(oldest));
            log_view.rows--;
        }
        g_free(rec);
    }
    if (handled > 0) update_log_counter();
    return G_SOURCE_CONTINUE;
}

static void on_clear_log_clicked(GtkButton *button, gpointer user_data) {
    (void)button;
    (void)user_data;
    GtkListBoxRow *row;
    while ((row = gtk_list_box_get_row_at_index(log_view.listbox, 0)) != NULL) {
        gtk_list_box_remove(log_view.listbox, GTK_WIDGET(row));
    }
    log_view.rows = 0;
    log_view.total = 0;
    log_view.blocked = 0;
    update_log_counter();
}

static GtkWidget* build_log_page() {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(vbox, 20);
    gtk_widget_set_margin_end(vbox, 20);
    gtk_widget_set_margin_bottom(vbox, 20);

    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *counter = gtk_label_new("");
    gtk_widget_set_hexpand(counter, TRUE);
    gtk_label_set_xalign(GTK_LABEL(counter), 0.0);
    gtk_widget_add_css_class(counter, "heading");
    GtkWidget *clear_btn = gtk_button_new_with_label("지우기");
    g_signal_connect(clear_btn, "clicked", G_CALLBACK(on_clear_log_clicked), NULL);
    gtk_box_append(GTK_BOX(top), counter);
    gtk_box_append(GTK_BOX(top), clear_btn);

    GtkWidget *listbox = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(listbox), GTK_SELECTION_NONE);
    gtk_list_box_set_placeholder(GTK_LIST_BOX(listbox), gtk_label_new("아직 기록된 쿼리가 없습니다"));
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), listbox);

    gtk_box_append(GTK_BOX(vbox), top);
    gtk_box_append(GTK_BOX(vbox), scroll);

    log_view.listbox = GTK_LIST_BOX(listbox);
    log_view.counter = GTK_LABEL(counter);
    log_view.rows = 0;
    log_view.total = 0;
    log_view.blocked = 0;
    update_log_counter();
    log_view.timer_id = g_timeout_add(250, drain_log, NULL);
    g_signal_connect(listbox, "destroy", G_CALLBACK(on_log_listbox_destroy), NULL);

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
    gtk_stack_add_titled(GTK_STACK(stack), build_log_page(), "log", "Log");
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
    g_signal_connect(app, "shutdown", G_CALLBACK(on_app_shutdown), NULL);
    
    int status = g_application_run(G_APPLICATION(app), 0, NULL);
    
    g_object_unref(app);
    
    return (!status) ? ERR_OK : ERR_GUI_INIT_FAILED;
}