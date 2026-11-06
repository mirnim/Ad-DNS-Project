#include <stdbool.h>
#ifndef DNS_SERVER_H
#define DNS_SERVER_H

#include "../errors.h"

ErrorEnum dns_server_start(bool ipv6_enabled);
ErrorEnum dns_server_stop(ErrorEnum error);

#endif
