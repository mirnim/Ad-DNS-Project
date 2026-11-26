#ifndef TYPES_H
#define TYPES_H

#include <stdint.h>
#include "../errors.h" // ErrorEnum lives there so DNS/GUI code sees the same type

#define MAX_LIST_SIZE 1024
#define MAX_DOMAIN_SIZE 256
#define MAX_CMD_SIZE 1024

typedef enum {
    DOMAIN_LIST_BLACK,
    DOMAIN_LIST_WHITE,
    DOMAIN_LIST_LOG
} DomainListTypeEnum;

typedef enum {
    IP_TYPE_V4,
    IP_TYPE_V6
} IPTypeEnum;

typedef struct {
    uint8_t a, b, c, d;
    uint16_t port;
} IPv4AddrStruct;

// IPv6 is not used by any DNS logic yet; kept only so IPUnion/IPStruct
// match the shape in the design doc without pretending v6 is implemented.
typedef struct {
    uint16_t segments[8];
    uint16_t port;
} IPv6AddrStruct;

typedef union {
    IPv4AddrStruct ipv4;
    IPv6AddrStruct ipv6;
} IPUnion;

typedef struct {
    IPUnion ip;
    IPTypeEnum type;
} IPStruct;

// capacity is separate from length (doc shows only length) so list_add can
// double the allocation instead of realloc-ing on every single insert.
typedef struct {
    int length;
    int capacity;
    char **domains;
    DomainListTypeEnum type;
} DomainListStruct;

typedef struct {
    IPStruct upstream; // real DNS server to forward non-blocked queries to
    IPStruct local;     // address/port this app's DNS server binds to
    int enabled;         // whether black/whitelist filtering is active
    int ipv6_enabled;    // whether the DNS server also listens on ::1 (applied on next start)
    // PowerShell commands run (as administrator) when the DNS switch turns
    // on/off, to point Windows' DNS at this app and back. Empty = default.
    char dns_apply_cmd[MAX_CMD_SIZE];
    char dns_reset_cmd[MAX_CMD_SIZE];
} Settings;

#endif
