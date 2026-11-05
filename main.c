#include <stdbool.h>
#include "DNS/dns_server.h"
#include "GUI/gui.h"
#include "errors.h"
#include "print_errors.h"

int main() {
    ErrorEnum err = dns_server_start(true);
    if (err != ERR_OK) {
        print_error(err);
        return 1;
    }
    gui_start();
    return 0;
}
