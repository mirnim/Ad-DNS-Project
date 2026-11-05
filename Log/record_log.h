#ifndef RECORD_LOG_H
#define RECORD_LOG_H

#include "../Core/types.h"
#include <glib.h>

// One line of connection history: which domain was queried and whether
// the DNS server blocked it.
typedef struct {
    char domain[MAX_DOMAIN_SIZE];
    int blocked; // 1 if blocked, 0 if forwarded upstream
} LogRecord;

// Thread-safe queue the DNS server thread pushes LogRecord* onto and the
// GUI thread drains (e.g. from a g_idle/g_timeout callback) to update the
// log view. Each popped record was heap-allocated with g_new and must be
// freed (g_free) by the consumer. NULL until record_log_init() runs.
extern GAsyncQueue *g_log_queue;

// Opens path for appending and creates g_log_queue. Safe to call once at
// startup; path is created if it doesn't exist yet.
ErrorEnum record_log_init(const char *path);

// Appends "domain,blocked\n" to the log file and pushes a copy of the
// record onto g_log_queue for the GUI to pick up.
void record_log_push(const char *domain, int blocked);

// Closes the log file opened by record_log_init. Does not drain or free
// g_log_queue, since the GUI thread may still be consuming it.
void record_log_close(void);

#endif
