#include <stdio.h>
#include "DNS/dns_server.h"
#include "GUI/gui.h"
#include "errors.h"

int main() {
    dns_server_start();
    gui_start();
    return 0;
}
