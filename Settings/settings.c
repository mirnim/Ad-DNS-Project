#include "settings.h"
#include "../List/ip_domain.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

static const Settings DEFAULT_SETTINGS = {
    .upstream = { .ip = { .ipv4 = { 8, 8, 8, 8, 53 } }, .type = IP_TYPE_V4 },
    .local    = { .ip = { .ipv4 = { 127, 0, 0, 1, 53 } }, .type = IP_TYPE_V4 },
    .enabled  = 1,
    .ipv6_enabled = 1,
    .dns_apply_cmd = DEFAULT_DNS_APPLY_CMD,
    .dns_reset_cmd = DEFAULT_DNS_RESET_CMD
};

// Copies cmd into dst (size MAX_CMD_SIZE); an empty/blank cmd means "use
// default_cmd" so clearing the field in the GUI restores the default.
static ErrorEnum set_cmd(char *dst, const char *cmd, const char *default_cmd) {
    const char *p = cmd ? cmd : "";
    while (isspace((unsigned char)*p)) p++;
    if (*p == '\0') p = default_cmd;
    if (strlen(p) >= MAX_CMD_SIZE) return ERR_INVALID_FORMAT;
    strcpy(dst, p);
    return ERR_OK;
}

ErrorEnum settings_load(const char *path, Settings *out) {
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        *out = DEFAULT_SETTINGS;
        settings_save(path, out);
        return ERR_FILE_NOT_FOUND;
    }

    Settings tmp = DEFAULT_SETTINGS;
    int seen_upstream = 0, seen_local = 0, seen_enabled = 0;

    // Long enough for a "dns_apply_cmd=..." line with a full-length command.
    char line[MAX_CMD_SIZE + 64];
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
        } else if (strcmp(key, "dns_apply_cmd") == 0) {
            // Optional; empty means default (see set_cmd).
            if (set_cmd(tmp.dns_apply_cmd, value, DEFAULT_DNS_APPLY_CMD) != ERR_OK) { fclose(f); return ERR_INVALID_FORMAT; }
        } else if (strcmp(key, "dns_reset_cmd") == 0) {
            if (set_cmd(tmp.dns_reset_cmd, value, DEFAULT_DNS_RESET_CMD) != ERR_OK) { fclose(f); return ERR_INVALID_FORMAT; }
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
    // A command equal to the default is saved empty, so the file keeps
    // following the default if it's ever improved.
    fprintf(f, "dns_apply_cmd=%s\n", strcmp(s->dns_apply_cmd, DEFAULT_DNS_APPLY_CMD) == 0 ? "" : s->dns_apply_cmd);
    fprintf(f, "dns_reset_cmd=%s\n", strcmp(s->dns_reset_cmd, DEFAULT_DNS_RESET_CMD) == 0 ? "" : s->dns_reset_cmd);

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

ErrorEnum settings_set_dns_apply_cmd(Settings *s, const char *cmd) {
    return set_cmd(s->dns_apply_cmd, cmd, DEFAULT_DNS_APPLY_CMD);
}

ErrorEnum settings_set_dns_reset_cmd(Settings *s, const char *cmd) {
    return set_cmd(s->dns_reset_cmd, cmd, DEFAULT_DNS_RESET_CMD);
}
