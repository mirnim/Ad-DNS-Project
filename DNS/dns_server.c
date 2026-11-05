// winsock2.h must be included before windows.h
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dns_server.h"
#include "../app_state.h"
#include "../domain_list.h"
#include "../record_log.h"

// Note: "#pragma comment(lib, ...)" only works with MSVC.
// With gcc (MSYS2), Winsock is linked via -lws2_32 in the Makefile.

#define BUFFER_SIZE 512
#define UPSTREAM_TIMEOUT_MS 3000

// All fields are in network byte order (big-endian).
// Flags are kept as one 16-bit value instead of bitfields, because
// C bitfield ordering is compiler-dependent and is reversed on x86.
struct DNS_HEADER {
    unsigned short id;         // Identification number
    unsigned short flags;      // QR | Opcode | AA | TC | RD | RA | Z | RCODE
    unsigned short q_count;    // Number of question entries
    unsigned short ans_count;  // Number of answer entries
    unsigned short auth_count; // Number of authority entries
    unsigned short add_count;  // Number of additional entries
};

#define DNS_FLAG_QR     0x8000
#define DNS_MASK_OPCODE 0x7800
#define DNS_FLAG_AA     0x0400
#define DNS_FLAG_RD     0x0100

#define DNS_TYPE_A   1
#define DNS_CLASS_IN 1

// Everything choose_action()'s function pointers need to build or forward
// a response. buffer/query_len are the raw request as received; block and
// forward both overwrite buffer in place to build the bytes they send back.
typedef struct {
    unsigned char *buffer;
    int query_len;
    int question_end; // offset just past QTYPE/QCLASS, i.e. where an answer record starts
    unsigned short qtype;
    unsigned short qclass;
} DnsQuery;

typedef void (*ResolveFunc)(SOCKET sock, struct sockaddr_in *client_addr, int client_len,
                             DnsQuery *q, const IPStruct *upstream);

// Decodes the (possibly multi-label) QNAME starting at *reader into out as
// a dotted string, advancing *reader past it (including the terminating
// zero-length label). Returns -1 and leaves *reader unspecified if the
// name is empty, runs past end, or overflows out_size.
// Pointer compression (0xC0 bytes) isn't expected in a question's first
// name, so packets that use it here are rejected rather than followed.
static int decode_qname(const unsigned char **reader_io, const unsigned char *end,
                         char *out, size_t out_size) {
    const unsigned char *reader = *reader_io;
    size_t pos = 0;

    while (reader < end) {
        unsigned char len = *reader;
        if (len == 0) {
            reader++;
            break;
        }
        if ((len & 0xC0) == 0xC0) return -1;
        reader++;
        if (reader + len > end) return -1;

        if (pos != 0) {
            if (pos + 1 >= out_size) return -1;
            out[pos++] = '.';
        }
        if (pos + len >= out_size) return -1;
        memcpy(out + pos, reader, len);
        pos += len;
        reader += len;
    }
    if (pos == 0) return -1;

    out[pos] = '\0';
    *reader_io = reader;
    return 0;
}

// Rewrites the request in q->buffer into a response with no (or an
// unroutable) answer, per the design doc's "0.0.0.0 for ads/trackers".
static void block_response(SOCKET sock, struct sockaddr_in *client_addr, int client_len,
                            DnsQuery *q, const IPStruct *upstream) {
    (void)upstream;

    struct DNS_HEADER *header = (struct DNS_HEADER *)q->buffer;
    unsigned short req_flags = ntohs(header->flags);
    unsigned short res_flags = DNS_FLAG_QR | DNS_FLAG_AA
                              | (req_flags & DNS_MASK_OPCODE)
                              | (req_flags & DNS_FLAG_RD); // RA = 0, RCODE = 0
    header->flags      = htons(res_flags);
    header->auth_count = 0;
    header->add_count  = 0; // drop any EDNS/OPT record from the request
    header->ans_count  = 0;

    unsigned char *reader = q->buffer + q->question_end;

    // Only A/IN queries get a real (unroutable) answer; anything else
    // (e.g. AAAA) gets an empty answer section, which is still "blocked"
    // in that it resolves to nothing.
    if (q->qtype == DNS_TYPE_A && q->qclass == DNS_CLASS_IN && q->question_end + 16 <= BUFFER_SIZE) {
        header->ans_count = htons(1);

        // Name: pointer compression back to the question's name (offset 12)
        *reader++ = 0xC0; *reader++ = 0x0C;
        *reader++ = 0x00; *reader++ = 0x01; // Type: A
        *reader++ = 0x00; *reader++ = 0x01; // Class: IN
        *reader++ = 0x00; *reader++ = 0x00; *reader++ = 0x00; *reader++ = 0x3C; // TTL: 60s
        *reader++ = 0x00; *reader++ = 0x04; // RDLENGTH: 4 bytes

        *reader++ = 0; *reader++ = 0; *reader++ = 0; *reader++ = 0; // 0.0.0.0
    }

    int response_len = (int)(reader - q->buffer);
    sendto(sock, (const char *)q->buffer, response_len, 0,
           (struct sockaddr *)client_addr, client_len);
}

// Forwards the raw request to upstream and relays whatever it answers
// straight back to the client. A timeout keeps a non-responding upstream
// from hanging this query forever; the client will just retry/time out.
static void forward_response(SOCKET sock, struct sockaddr_in *client_addr, int client_len,
                              DnsQuery *q, const IPStruct *upstream) {
    SOCKET up_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (up_sock == INVALID_SOCKET) return;

    DWORD timeout_ms = UPSTREAM_TIMEOUT_MS;
    setsockopt(up_sock, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout_ms, sizeof(timeout_ms));

    struct sockaddr_in upstream_addr;
    memset(&upstream_addr, 0, sizeof(upstream_addr));
    upstream_addr.sin_family = AF_INET;
    IPv4AddrStruct up = upstream->ip.ipv4;
    upstream_addr.sin_addr.s_addr = htonl(((uint32_t)up.a << 24) | ((uint32_t)up.b << 16)
                                         | ((uint32_t)up.c << 8) | up.d);
    upstream_addr.sin_port = htons(up.port);

    if (sendto(up_sock, (const char *)q->buffer, q->query_len, 0,
               (struct sockaddr *)&upstream_addr, sizeof(upstream_addr)) == SOCKET_ERROR) {
        closesocket(up_sock);
        return;
    }

    // Reuse q->buffer for the reply: the request bytes aren't needed anymore.
    int response_len = recvfrom(up_sock, (char *)q->buffer, BUFFER_SIZE, 0, NULL, NULL);
    closesocket(up_sock);
    if (response_len == SOCKET_ERROR) return;

    sendto(sock, (const char *)q->buffer, response_len, 0,
           (struct sockaddr *)client_addr, client_len);
}

static ResolveFunc choose_action(int blocked) {
    return blocked ? block_response : forward_response;
}

int dns_server(void) {
    WSADATA wsaData;
    SOCKET server_socket = INVALID_SOCKET;
    struct sockaddr_in server_addr, client_addr;
    unsigned char buffer[BUFFER_SIZE];

    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        printf("Winsock initialization failed. Error: %d\n", WSAGetLastError());
        return 1;
    }

    server_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (server_socket == INVALID_SOCKET) {
        printf("Socket creation failed. Error: %d\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }

    g_mutex_lock(&g_state_mutex);
    IPv4AddrStruct local = g_settings.local.ip.ipv4;
    g_mutex_unlock(&g_state_mutex);

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = htonl(((uint32_t)local.a << 24) | ((uint32_t)local.b << 16)
                                       | ((uint32_t)local.c << 8) | local.d);
    server_addr.sin_port = htons(local.port);

    if (bind(server_socket, (struct sockaddr *)&server_addr, sizeof(server_addr)) == SOCKET_ERROR) {
        printf("Bind failed. Error: %d\nRun as Administrator if port %u is blocked.\n",
               WSAGetLastError(), local.port);
        closesocket(server_socket);
        WSACleanup();
        return 1;
    }

    printf("DNS server is listening on %u.%u.%u.%u:%u...\n", local.a, local.b, local.c, local.d, local.port);
    fflush(stdout);

    while (1) {
        int client_addr_len = sizeof(client_addr); // must be reset every call
        int bytes_received = recvfrom(server_socket, (char *)buffer, BUFFER_SIZE, 0,
                                       (struct sockaddr *)&client_addr, &client_addr_len);
        if (bytes_received == SOCKET_ERROR) {
            printf("Receive failed. Error: %d\n", WSAGetLastError());
            continue;
        }
        if (bytes_received < (int)sizeof(struct DNS_HEADER)) continue;

        unsigned char *end = buffer + bytes_received;
        struct DNS_HEADER *header = (struct DNS_HEADER *)buffer;

        // Only handle standard queries with exactly one question
        if ((ntohs(header->flags) & DNS_FLAG_QR) || ntohs(header->q_count) != 1) continue;

        const unsigned char *reader = buffer + sizeof(struct DNS_HEADER);
        char domain[MAX_DOMAIN_SIZE];
        if (decode_qname(&reader, end, domain, sizeof(domain)) != 0) continue;
        if (reader + 4 > end) continue;

        DnsQuery q;
        q.buffer      = buffer;
        q.query_len   = bytes_received;
        q.qtype       = (unsigned short)((reader[0] << 8) | reader[1]);
        q.qclass      = (unsigned short)((reader[2] << 8) | reader[3]);
        q.question_end = (int)((reader + 4) - buffer);

        g_mutex_lock(&g_state_mutex);
        int enabled      = g_settings.enabled;
        int whitelisted  = list_contains(&g_whitelist, domain);
        int blacklisted  = !whitelisted && list_contains(&g_blacklist, domain);
        int blocked      = enabled && blacklisted;
        IPStruct upstream = g_settings.upstream;
        g_mutex_unlock(&g_state_mutex);

        ResolveFunc action = choose_action(blocked);
        action(server_socket, &client_addr, client_addr_len, &q, &upstream);

        record_log_push(domain, blocked);
    }

    closesocket(server_socket);
    WSACleanup();
    return 0;
}
