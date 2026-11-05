#include <glib.h>
#include "DNS/dns_server.h"
#include "GUI/gui.h"
#include "app_state.h"
#include "print_errors.h"

// dns_server_start() loops forever, so run it on a background thread
// instead of blocking the GTK main loop.
static gpointer dns_thread(gpointer data) {
    (void)data;
    ErrorEnum err = dns_server_start();
    if (err != ERR_OK) print_error(err);
    return NULL;
}

int main(void) {
    // Must run before the DNS thread or any GUI widget touches
    // g_settings/g_blacklist/g_whitelist.
    app_state_init();

    GThread *thread = g_thread_new("dns-server", dns_thread, NULL);
    g_thread_unref(thread); // let it run detached

    ErrorEnum err = gui_start(); // blocks until the window is closed
    if (err != ERR_OK) print_error(err);

    return err == ERR_OK ? 0 : 1;
}
