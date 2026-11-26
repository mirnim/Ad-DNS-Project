#include "settings.h"
#include "../List/ip_domain.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static const Settings DEFAULT_SETTINGS = {
    .upstream = { .ip = { .ipv4 = { 8, 8, 8, 8, 53 } }, .type = IP_TYPE_V4 },
    .local    = { .ip = { .ipv4 = { 127, 0, 0, 1, 53 } }, .type = IP_TYPE_V4 },
    .enabled  = 1,
    .ipv6_enabled = 1
};

ErrorEnum settings_load(const char *path, Settings *out) {
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        *out = DEFAULT_SETTINGS;
        settings_save(path, out);
        return ERR_FILE_NOT_FOUND;
    }

    Settings tmp = DEFAULT_SETTINGS;
    int seen_upstream = 0, seen_local = 0, seen_enabled = 0;

    char line[256];
    while (fgets(line, sizeof(line), f) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        char *eq = strchr(line, '=');
        if (eq == NULL) continue;
        *eq = '\0';
        const char *key = line;
        const char *value = eq + 1;

        if (strcmp(key, "upstream") == 0) {
            if (ip_parse(value, &tmp.upstream) != ERR_OK) { fclose(f); return ERR_INVALID_FORMAT; }
            seen_upstream = 1;
        } else if (strcmp(key, "local") == 0) {
            if (ip_parse(value, &tmp.local) != ERR_OK) { fclose(f); return ERR_INVALID_FORMAT; }
            seen_local = 1;
        } else if (strcmp(key, "enabled") == 0) {
            if (value[0] != '0' && value[0] != '1') { fclose(f); return ERR_INVALID_FORMAT; }
            tmp.enabled = (value[0] == '1');
            seen_enabled = 1;
        } else if (strcmp(key, "ipv6") == 0) {
            // Optional key: older settings.txt files don't have it, so it
            // keeps the default (1) instead of failing the whole load.
            if (value[0] != '0' && value[0] != '1') { fclose(f); return ERR_INVALID_FORMAT; }
            tmp.ipv6_enabled = (value[0] == '1');
        }
    }
    fclose(f);

    if (!seen_upstream || !seen_local || !seen_enabled) return ERR_INVALID_FORMAT;

    *out = tmp;
    return ERR_OK;
}

ErrorEnum settings_save(const char *path, const Settings *s) {
    FILE *f = fopen(path, "w");
    if (f == NULL) return ERR_FILE_NOT_FOUND;

    char buf[32];
    ip_format(&s->upstream.ip.ipv4, buf);
    fprintf(f, "upstream=%s\n", buf);
    ip_format(&s->local.ip.ipv4, buf);
    fprintf(f, "local=%s\n", buf);
    fprintf(f, "enabled=%d\n", s->enabled ? 1 : 0);
    fprintf(f, "ipv6=%d\n", s->ipv6_enabled ? 1 : 0);

    fclose(f);
    return ERR_OK;
}

ErrorEnum settings_set_upstream(Settings *s, const char *addr_text) {
    IPStruct parsed;
    ErrorEnum err = ip_parse(addr_text, &parsed);
    if (err != ERR_OK) return err;
    s->upstream = parsed;
    return ERR_OK;
}
