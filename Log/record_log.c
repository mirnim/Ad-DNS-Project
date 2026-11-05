#include "record_log.h"
#include <stdio.h>
#include <string.h>

GAsyncQueue *g_log_queue = NULL;
static FILE *log_file = NULL;

ErrorEnum record_log_init(const char *path) {
    if (g_log_queue == NULL) g_log_queue = g_async_queue_new();

    log_file = fopen(path, "a");
    if (log_file == NULL) return ERR_FILE_NOT_FOUND;
    return ERR_OK;
}

void record_log_push(const char *domain, int blocked) {
    if (log_file != NULL) {
        fprintf(log_file, "%s,%d\n", domain, blocked);
        fflush(log_file); // flush so a crash doesn't lose recent history
    }

    if (g_log_queue != NULL) {
        LogRecord *rec = g_new(LogRecord, 1);
        strncpy(rec->domain, domain, MAX_DOMAIN_SIZE - 1);
        rec->domain[MAX_DOMAIN_SIZE - 1] = '\0';
        rec->blocked = blocked;
        g_async_queue_push(g_log_queue, rec);
    }
}

void record_log_close(void) {
    if (log_file != NULL) {
        fclose(log_file);
        log_file = NULL;
    }
}
