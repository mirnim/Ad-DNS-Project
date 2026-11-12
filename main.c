#include <stdbool.h>
#include "Core/app_state.h"
#include "DNS/dns_server.h"
#include "GUI/gui.h"
#include "errors.h"
#include "print_errors.h"

int main() {
    app_state_init();
    ErrorEnum err = gui_start();
    if (err != ERR_OK) {
        print_error(err);
    }
    dns_server_stop(ERR_OK);
    app_state_save_and_free();
    return 0;
}
