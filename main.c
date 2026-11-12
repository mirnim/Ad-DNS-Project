#include <stdbool.h>
#include "DNS/dns_server.h"
#include "GUI/gui.h"
#include "errors.h"
#include "print_errors.h"

int main() {
    ErrorEnum err = gui_start();
    if (err != ERR_OK) {
        print_error(err);
    }
    dns_server_stop(ERR_OK);
    return 0;
}
