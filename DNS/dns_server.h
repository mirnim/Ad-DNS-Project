#ifndef DNS_SERVER_H
#define DNS_SERVER_H

#include "../errors.h"

ErrorEnum dns_server_start(void);
ErrorEnum dns_server_stop(void);

#endif
