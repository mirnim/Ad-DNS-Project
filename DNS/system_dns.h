#ifndef SYSTEM_DNS_H
#define SYSTEM_DNS_H

#include <stdbool.h>
#include "../errors.h"

// Points Windows' DNS at this app / back to normal by running a PowerShell
// command as administrator. Windows shows a UAC prompt each time (unless the
// app already runs as admin). Both calls BLOCK until PowerShell finishes or
// the prompt is answered, so call them off the GTK thread (or at shutdown).
//
// Returns ERR_OK, ERR_DNS_CONFIG_CANCELLED (user said "No" to the prompt) or
// ERR_DNS_CONFIG_FAILED (PowerShell couldn't start, timed out, or the
// command threw an error).
ErrorEnum system_dns_apply(const char *ps_command);
ErrorEnum system_dns_reset(const char *ps_command);

// True after a successful system_dns_apply() until a successful
// system_dns_reset(), i.e. while Windows is pointed at this app.
bool system_dns_is_applied(void);

#endif
