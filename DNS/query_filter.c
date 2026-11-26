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

// True if domain or any of its parent domains is in list, so that a
// blacklisted "doubleclick.net" also matches "ad.doubleclick.net".
// Caller must hold g_state_mutex.
static bool list_contains_domain_or_parent(const DomainListStruct *list, const char *domain) {
    const char *p = domain;
    while (p != NULL && *p != '\0') {
        if (list_contains(list, p)) return true;
        p = strchr(p, '.');
        if (p != NULL) p++; // step past the dot to the parent domain
    }
    return false;
}

bool dns_query_is_allowed(const char *query, int query_len) {
    char domain[MAX_DOMAIN_SIZE];
    if (dns_query_extract_domain(query, query_len, domain) != ERR_OK) {
        return false; // can't tell what's being asked for, so don't forward it
    }

    g_mutex_lock(&g_state_mutex);
    bool whitelisted = list_contains_domain_or_parent(&g_whitelist, domain);
    bool blacklisted = g_settings.enabled && list_contains_domain_or_parent(&g_blacklist, domain);
    g_mutex_unlock(&g_state_mutex);

    bool allowed = whitelisted || !blacklisted;
    record_log_push(domain, allowed ? 0 : 1);
    return allowed;
}
