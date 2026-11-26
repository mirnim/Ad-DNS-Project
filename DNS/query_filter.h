#ifndef QUERY_FILTER_H
#define QUERY_FILTER_H

#include <stdbool.h>
#include "../Core/types.h"

// Parses the QNAME out of a raw DNS query packet (wire format, label
// sequence starting right after the 12-byte header) into domain_out, which
// must have room for MAX_DOMAIN_SIZE bytes. Returns ERR_OK on success,
// ERR_INVALID_FORMAT if the packet is truncated, empty, or uses label
// compression (not valid in a question's QNAME).
ErrorEnum dns_query_extract_domain(const char *query, int query_len, char *domain_out);

// Decides whether a raw DNS query should be forwarded upstream ("passes")
// or blocked, based on g_settings.enabled, g_blacklist and g_whitelist
// (Core/app_state.h). A domain matches a list entry if it equals the entry
// or is a subdomain of it ("ad.example.com" matches "example.com").
// A whitelisted domain always passes; a blacklisted
// domain is blocked only while filtering is enabled. Also pushes a
// LogRecord for the query via record_log_push.
// Returns true if the query should be forwarded, false if it should be
// blocked (including when the domain can't be parsed out of the packet).
bool dns_query_is_allowed(const char *query, int query_len);

#endif
