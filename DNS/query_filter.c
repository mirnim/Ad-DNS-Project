#include "query_filter.h"
#include "../Core/app_state.h"
#include "../List/domain_list.h"
#include "../Log/record_log.h"
#include <string.h>

ErrorEnum dns_query_extract_domain(const char *query, int query_len, char *domain_out) {
    if (query == NULL || domain_out == NULL || query_len < 13) return ERR_INVALID_FORMAT;

    int pos = 12; // skip the fixed-size DNS header
    int out_len = 0;

    while (pos < query_len) {
        unsigned char label_len = (unsigned char)query[pos++];
        if (label_len == 0) break; // terminating zero-length label

        if ((label_len & 0xC0) != 0) return ERR_INVALID_FORMAT; // no compression in a question
        if (pos + label_len > query_len) return ERR_INVALID_FORMAT;
        if (out_len + label_len + 2 > MAX_DOMAIN_SIZE) return ERR_INVALID_FORMAT;

        if (out_len > 0) domain_out[out_len++] = '.';
        memcpy(domain_out + out_len, query + pos, label_len);
        out_len += label_len;
        pos += label_len;
    }

    if (out_len == 0) return ERR_INVALID_FORMAT;
    domain_out[out_len] = '\0';
    return ERR_OK;
}

bool dns_query_is_allowed(const char *query, int query_len) {
    char domain[MAX_DOMAIN_SIZE];
    if (dns_query_extract_domain(query, query_len, domain) != ERR_OK) {
        return false; // can't tell what's being asked for, so don't forward it
    }

    g_mutex_lock(&g_state_mutex);
    bool whitelisted = list_contains(&g_whitelist, domain) != 0;
    bool blacklisted = g_settings.enabled && list_contains(&g_blacklist, domain) != 0;
    g_mutex_unlock(&g_state_mutex);

    bool allowed = whitelisted || !blacklisted;
    record_log_push(domain, allowed ? 0 : 1);
    return allowed;
}
