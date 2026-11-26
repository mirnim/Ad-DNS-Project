#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "../errors.h"
#include "../print_errors.h"
#include "../Core/app_state.h"
#include "dns_server.h"
#include "query_filter.h"
#include <string.h>
#include <stdbool.h>
#include <glib.h>

// Windows-only ioctl: stops recvfrom() on a UDP socket from failing with
// WSAECONNRESET after a reply we sent bounced back as "port unreachable"
// (e.g. the client gave up before our answer arrived).
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

static SOCKET sockv4 = INVALID_SOCKET, sockv6 = INVALID_SOCKET, cloudflare_sock = INVALID_SOCKET;
static struct sockaddr_in cloudflare_addr;
static GThread *dns_thread = NULL;
static gint running = 0;
static bool wsa_started = false;

static ErrorEnum close_sockets() {
    if (sockv4 != INVALID_SOCKET) {closesocket(sockv4); sockv4 = INVALID_SOCKET;}
    if (sockv6 != INVALID_SOCKET) {closesocket(sockv6); sockv6 = INVALID_SOCKET;}
    if (cloudflare_sock != INVALID_SOCKET) {closesocket(cloudflare_sock); cloudflare_sock = INVALID_SOCKET;}
    // Only clean up Winsock if WSAStartup actually succeeded; otherwise
    // WSACleanup just fails (and stop-without-start would report an error).
    if (wsa_started) {
        wsa_started = false;
        if (WSACleanup() != 0) return ERR_WSACLEANUP_FAILED;
    }
    return ERR_OK;
}

static void disable_udp_connreset(SOCKET s) {
    BOOL off = FALSE;
    DWORD bytes = 0;
    WSAIoctl(s, SIO_UDP_CONNRESET, &off, sizeof(off), NULL, 0, &bytes, NULL, NULL);
}

// Builds a "this domain doesn't exist" (NXDOMAIN) answer for a blocked query,
// so the client gives up immediately instead of waiting for a timeout.
// The reply is the query's header + question with the response flags set.
static ErrorEnum dns_build_nxdomain(const char *query, int query_len, char *reply, int reply_size, int *reply_len) {
    // Find where the question section ends: QNAME labels, then QTYPE + QCLASS.
    int pos = 12;
    while (pos < query_len && query[pos] != 0) {
        unsigned char label_len = (unsigned char)query[pos];
        if ((label_len & 0xC0) != 0) return ERR_INVALID_FORMAT;
        pos += 1 + label_len;
    }
    int question_end = pos + 1 + 4; // zero byte ending QNAME, then QTYPE(2) + QCLASS(2)
    if (question_end > query_len || question_end > reply_size) return ERR_INVALID_FORMAT;

    memcpy(reply, query, question_end);
    reply[2] = (char)(((unsigned char)query[2] & 0x79) | 0x80); // QR=1, keep opcode + RD, clear AA/TC
    reply[3] = (char)0x83;                                     // RA=1, RCODE=3 (NXDOMAIN)
    reply[4] = 0; reply[5] = 1;                                // QDCOUNT = 1
    memset(reply + 6, 0, 6);                                   // ANCOUNT = NSCOUNT = ARCOUNT = 0
    *reply_len = question_end;
    return ERR_OK;
}

static ErrorEnum dns_handle_query(const char *query, int query_len, char *reply, int reply_size, int *reply_len) {
    if (query_len < 12) return ERR_INVALID_FORMAT;

    // Blacklist/whitelist check (also logs the query for the GUI).
    if (!dns_query_is_allowed(query, query_len)) {
        return dns_build_nxdomain(query, query_len, reply, reply_size, reply_len);
    }

    if (SOCKET_ERROR == sendto(cloudflare_sock, query, query_len, 0, (struct sockaddr*)&cloudflare_addr, sizeof(cloudflare_addr))) {
        return ERR_UPSTREAM_QUERY_FAILED;
    }

    // Keep reading until we get the reply to *this* query. A reply that
    // arrived late for an earlier, timed-out query is still sitting in the
    // socket's queue; reading it and giving up would leave us one reply
    // behind for every query after it. A real error (incl. the 3 s timeout)
    // ends the loop.
    for (;;) {
        struct sockaddr_in from;
        int from_len = sizeof(from);
        int n = recvfrom(cloudflare_sock, reply, reply_size, 0, (struct sockaddr*)&from, &from_len);
        if (n == SOCKET_ERROR) return ERR_UPSTREAM_QUERY_FAILED;

        if (from.sin_addr.s_addr != cloudflare_addr.sin_addr.s_addr || from.sin_port != cloudflare_addr.sin_port) {
            continue; // not from our upstream server, ignore it
        }
        if (n < 2 || reply[0] != query[0] || reply[1] != query[1]) {
            continue; // stale reply to an earlier query, discard it
        }
        *reply_len = n;
        return ERR_OK;
    }
}

static void dns_serve_one(SOCKET sock, char *query, int query_size, char *reply, int reply_size) {
    struct sockaddr_storage client;
    int client_len = sizeof(client);
    int query_len = recvfrom(sock, query, query_size, 0, (struct sockaddr*)&client, &client_len);
    if (query_len == SOCKET_ERROR) return;

    int reply_len;
    ErrorEnum err = dns_handle_query(query, query_len, reply, reply_size, &reply_len);
    if (err == ERR_OK) {
        sendto(sock, reply, reply_len, 0, (struct sockaddr*)&client, client_len);
    } else {
        print_error(err);
    }
}

static gpointer dns_server_run(gpointer data) {
    (void)data;
    char query[4096], reply[4096];
    fd_set readfds;

    while (g_atomic_int_get(&running)){
        FD_ZERO(&readfds);
        FD_SET(sockv4, &readfds);
        if (sockv6 != INVALID_SOCKET) FD_SET(sockv6, &readfds);

        // Short timeout so dns_server_stop() (which waits for this thread)
        // doesn't freeze the GUI for long.
        struct timeval time_value;
        time_value.tv_sec = 0;
        time_value.tv_usec = 250 * 1000;

        int select_err = select(0, &readfds, NULL, NULL, &time_value);
        if (select_err == 0) continue;
        if (select_err == SOCKET_ERROR) break;

        if (FD_ISSET(sockv4, &readfds)) dns_serve_one(sockv4, query, sizeof(query), reply, sizeof(reply));
        if (sockv6 != INVALID_SOCKET && FD_ISSET(sockv6, &readfds)) dns_serve_one(sockv6, query, sizeof(query), reply, sizeof(reply));
    }

    return NULL;
}

ErrorEnum dns_server_start(bool ipv6_enabled){
    WSADATA wsadata;
    struct sockaddr_in addrv4;
    struct sockaddr_in6 addrv6;

    if (dns_thread) return ERR_OK;

    memset(&addrv4, 0, sizeof(addrv4));
    memset(&cloudflare_addr, 0, sizeof(cloudflare_addr));
    memset(&addrv6, 0, sizeof(addrv6));

    if (WSAStartup(MAKEWORD(2, 2), &wsadata) != 0) return ERR_WINSOCK_INIT_FAILED;
    wsa_started = true;

    sockv4 = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (ipv6_enabled) sockv6 = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
    cloudflare_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

    if (sockv4 == INVALID_SOCKET || (ipv6_enabled && sockv6 == INVALID_SOCKET) || cloudflare_sock == INVALID_SOCKET) {
        close_sockets();
        return ERR_SOCKET_CREATION_FAILED;
    }

    addrv4.sin_family = AF_INET;
    addrv4.sin_addr.S_un.S_addr = inet_addr("127.0.0.1");
    addrv4.sin_port = htons(53);

    int bind_v4 = bind(sockv4, (struct sockaddr*)&addrv4, sizeof(addrv4));
    if (bind_v4 == SOCKET_ERROR) {
        close_sockets();
        return ERR_BIND_SOCKET_FAILED;
    }
    disable_udp_connreset(sockv4);

    DWORD timeout_ms = 3000; // Winsock wants a DWORD in milliseconds here, not a timeval
    int set_cloudflare_sockopt = setsockopt(cloudflare_sock, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout_ms, sizeof(timeout_ms));
    if (set_cloudflare_sockopt == SOCKET_ERROR) {
        close_sockets();
        return ERR_SOCKET_CREATION_FAILED;
    }

    // Upstream server comes from the Settings page (g_settings.upstream);
    // falls back to Cloudflare's 1.0.0.1:53 if none is set.
    g_mutex_lock(&g_state_mutex);
    IPv4AddrStruct up = g_settings.upstream.ip.ipv4;
    g_mutex_unlock(&g_state_mutex);

    cloudflare_addr.sin_family = AF_INET;
    if (up.a == 0 && up.b == 0 && up.c == 0 && up.d == 0) {
        cloudflare_addr.sin_addr.S_un.S_addr = inet_addr("1.0.0.1");
        cloudflare_addr.sin_port = htons(53);
    } else {
        cloudflare_addr.sin_addr.S_un.S_un_b.s_b1 = up.a;
        cloudflare_addr.sin_addr.S_un.S_un_b.s_b2 = up.b;
        cloudflare_addr.sin_addr.S_un.S_un_b.s_b3 = up.c;
        cloudflare_addr.sin_addr.S_un.S_un_b.s_b4 = up.d;
        cloudflare_addr.sin_port = htons(up.port ? up.port : 53);
    }

    if (ipv6_enabled) {
        addrv6.sin6_family = AF_INET6;
        addrv6.sin6_addr = in6addr_loopback;
        addrv6.sin6_port = htons(53);

        int bind_v6 = bind(sockv6, (struct sockaddr*)&addrv6, sizeof(addrv6));
        if (bind_v6 == SOCKET_ERROR) {
            close_sockets();
            return ERR_BIND_SOCKET_FAILED;
        }
        disable_udp_connreset(sockv6);
    }

    g_atomic_int_set(&running, 1);
    dns_thread = g_thread_new("dns", dns_server_run, NULL);
    return ERR_OK;
}

ErrorEnum dns_server_stop(ErrorEnum error) {
    g_atomic_int_set(&running, 0);
    if (dns_thread) {
        g_thread_join(dns_thread);
        dns_thread = NULL;
    }
    ErrorEnum close_err = close_sockets();
    return (error != ERR_OK) ? error : close_err;
}
