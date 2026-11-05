#ifndef IP_DOMAIN_H
#define IP_DOMAIN_H

#include "../Core/types.h"

// Parses "a.b.c.d" or "a.b.c.d:port" into *out. Port defaults to 53 when
// omitted. On failure *out is left untouched.
ErrorEnum ip_parse(const char *text, IPStruct *out);

// Formats an IPv4 address back into "a.b.c.d:port" form.
// out must have room for at least 22 bytes ("255.255.255.255:65535\0").
void ip_format(const IPv4AddrStruct *ip, char *out);

// Extracts the domain from a URL or bare domain string, strips the
// "http://"/"https://" scheme and any path/query, lowercases it, and
// validates the result. out must have room for MAX_DOMAIN_SIZE bytes.
ErrorEnum url_to_domain(const char *url, char *out);

#endif
