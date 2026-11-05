#include "ip_domain.h"
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>

static int read_number(const char **p, long *value) {
    char *end;
    long v = strtol(*p, &end, 10);
    if (end == *p) return 0; // no digits consumed
    *value = v;
    *p = end;
    return 1;
}

ErrorEnum ip_parse(const char *text, IPStruct *out) {
    if (text == NULL || out == NULL) return ERR_INVALID_FORMAT;

    long parts[4];
    const char *p = text;

    for (int i = 0; i < 4; i++) {
        if (!read_number(&p, &parts[i])) return ERR_INVALID_FORMAT;
        if (i < 3) {
            if (*p != '.') return ERR_INVALID_FORMAT;
            p++;
        }
    }

    long port = 53;
    if (*p == ':') {
        p++;
        if (!read_number(&p, &port)) return ERR_INVALID_FORMAT;
    }

    if (*p != '\0') return ERR_INVALID_FORMAT; // leftover characters

    for (int i = 0; i < 4; i++) {
        if (parts[i] < 0 || parts[i] > 255) return ERR_INVALID_FORMAT;
    }
    if (port < 1 || port > 65535) return ERR_INVALID_FORMAT;

    out->type = IP_TYPE_V4;
    out->ip.ipv4.a = (uint8_t)parts[0];
    out->ip.ipv4.b = (uint8_t)parts[1];
    out->ip.ipv4.c = (uint8_t)parts[2];
    out->ip.ipv4.d = (uint8_t)parts[3];
    out->ip.ipv4.port = (uint16_t)port;
    return ERR_OK;
}

void ip_format(const IPv4AddrStruct *ip, char *out) {
    sprintf(out, "%u.%u.%u.%u:%u", ip->a, ip->b, ip->c, ip->d, ip->port);
}

static int prefix_matches_ci(const char *text, const char *prefix) {
    size_t n = strlen(prefix);
    for (size_t i = 0; i < n; i++) {
        if (text[i] == '\0') return 0;
        if (tolower((unsigned char)text[i]) != prefix[i]) return 0;
    }
    return 1;
}

ErrorEnum url_to_domain(const char *url, char *out) {
    if (url == NULL || out == NULL) return ERR_INVALID_FORMAT;

    const char *p = url;
    if (prefix_matches_ci(p, "https://")) {
        p += 8;
    } else if (prefix_matches_ci(p, "http://")) {
        p += 7;
    }

    size_t len = 0;
    while (p[len] != '\0' && p[len] != '/' && p[len] != '?' && p[len] != '#') {
        len++;
    }
    if (len == 0 || len >= MAX_DOMAIN_SIZE) return ERR_INVALID_FORMAT;

    char buf[MAX_DOMAIN_SIZE];
    int dot_count = 0;
    for (size_t i = 0; i < len; i++) {
        char lc = (char)tolower((unsigned char)p[i]);
        int is_alnum = (lc >= 'a' && lc <= 'z') || (lc >= '0' && lc <= '9');
        if (!is_alnum && lc != '-' && lc != '.') return ERR_INVALID_FORMAT;

        if (lc == '.' || lc == '-') {
            if (i == 0 || i == len - 1) return ERR_INVALID_FORMAT; // can't lead/trail with . or -
            if (lc == '.' && p[i - 1] == '.') return ERR_INVALID_FORMAT; // no ".."
        }
        if (lc == '.') dot_count++;
        buf[i] = lc;
    }
    if (dot_count == 0) return ERR_INVALID_FORMAT; // must look like a domain (has a dot)

    buf[len] = '\0';
    strcpy(out, buf);
    return ERR_OK;
}
