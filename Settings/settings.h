#ifndef SETTINGS_H
#define SETTINGS_H

#include "../Core/types.h"

// Default PowerShell commands for the DNS switch. They change every adapter
// that has a default internet route (found by interface number, so adapter
// names like "Wi-Fi"/"이더넷" don't matter), then flush Windows' DNS cache.
//
// In the apply command, DNS_SERVERS_PLACEHOLDER is replaced when the switch
// turns on: with '127.0.0.1','::1' if the IPv6 setting is on, or just
// '127.0.0.1' if it's off (the server then doesn't listen on ::1, so Windows
// must not be told to use it).
#define DNS_SERVERS_PLACEHOLDER "{servers}"
#define DEFAULT_DNS_APPLY_CMD \
    "Get-NetRoute -DestinationPrefix 0.0.0.0/0 | Select-Object -ExpandProperty ifIndex -Unique | " \
    "ForEach-Object { Set-DnsClientServerAddress -InterfaceIndex $_ -ResetServerAddresses; " \
    "Set-DnsClientServerAddress -InterfaceIndex $_ -ServerAddresses " DNS_SERVERS_PLACEHOLDER " }; " \
    "ipconfig /flushdns"
#define DEFAULT_DNS_RESET_CMD \
    "Get-NetRoute -DestinationPrefix 0.0.0.0/0 | Select-Object -ExpandProperty ifIndex -Unique | " \
    "ForEach-Object { Set-DnsClientServerAddress -InterfaceIndex $_ -ResetServerAddresses }; " \
    "ipconfig /flushdns"

// Sets s->dns_apply_cmd / s->dns_reset_cmd. An empty (or all-space) command
// means "use the default". Returns ERR_INVALID_FORMAT if it's too long.
ErrorEnum settings_set_dns_apply_cmd(Settings *s, const char *cmd);
ErrorEnum settings_set_dns_reset_cmd(Settings *s, const char *cmd);

// Reads "key=value" lines (upstream, local, enabled) from path into *out.
// If the file doesn't exist, writes a default one (upstream=8.8.8.8:53,
// local=127.0.0.1:53, enabled=1) and returns ERR_FILE_NOT_FOUND, with *out
// set to those defaults. Returns ERR_INVALID_FORMAT if the file exists but
// a key is missing or malformed; *out is left untouched in that case.
ErrorEnum settings_load(const char *path, Settings *out);

// Writes upstream/local/enabled as three "key=value" lines to path.
ErrorEnum settings_save(const char *path, const Settings *s);

// Validates addr_text with ip_parse and, only on success, overwrites
// s->upstream. On failure s is left untouched.
ErrorEnum settings_set_upstream(Settings *s, const char *addr_text);

#endif
