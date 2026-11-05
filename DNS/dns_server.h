#ifndef DNS_SERVER_H
#define DNS_SERVER_H

#include "../errors.h"

// Loops forever handling queries; only returns (with a non-ERR_OK code)
// if setup (Winsock, socket, bind) fails. Run on a background thread.
ErrorEnum dns_server_start(void);

#endif
