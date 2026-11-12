#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "../errors.h"
#include "dns_server.h"
#include "query_filter.h"
#include "../List/ip_domain.h"
#include <string.h>
#include <stdbool.h>
#include <glib.h>

static SOCKET sockv4 = INVALID_SOCKET, sockv6 = INVALID_SOCKET, cloudflare_sock = INVALID_SOCKET;
static struct sockaddr_in cloudflare_addr;
static GThread *dns_thread = NULL;
static gint running = 0;

// Converts our own IPStruct (Core/types.h) into the sockaddr_in/sockaddr_in6
// winsock uses for bind()/sendto(). Written into a sockaddr_storage so one
// function can hand back either address family; *out_len is the size the
// caller should pass to bind()/connect() for the family that was written.
static ErrorEnum ip_struct_to_sockaddr(const IPStruct *ip, struct sockaddr_storage *out, int *out_len) {
    memset(out, 0, sizeof(*out));

    if (ip->type == IP_TYPE_V4) {
        struct sockaddr_in *addr = (struct sockaddr_in *)out;
        addr->sin_family = AF_INET;
        addr->sin_port = htons(ip->ip.ipv4.port);
        addr->sin_addr.S_un.S_un_b.s_b1 = ip->ip.ipv4.a;
        addr->sin_addr.S_un.S_un_b.s_b2 = ip->ip.ipv4.b;
        addr->sin_addr.S_un.S_un_b.s_b3 = ip->ip.ipv4.c;
        addr->sin_addr.S_un.S_un_b.s_b4 = ip->ip.ipv4.d;
        *out_len = sizeof(*addr);
        return ERR_OK;
    }

    if (ip->type == IP_TYPE_V6) {
        struct sockaddr_in6 *addr = (struct sockaddr_in6 *)out;
        addr->sin6_family = AF_INET6;
        addr->sin6_port = htons(ip->ip.ipv6.port);
        for (int i = 0; i < 8; i++) {
            addr->sin6_addr.u.Word[i] = htons(ip->ip.ipv6.segments[i]);
        }
        *out_len = sizeof(*addr);
        return ERR_OK;
    }

    return ERR_INVALID_FORMAT;
}

static ErrorEnum dns_handle_query(const char *query, int query_len, char *reply, int reply_size, int *reply_len) {
    if (query_len < 12) return ERR_INVALID_FORMAT;

    if (!dns_query_is_allowed(query, query_len)) {
        return ERR_QUERY_BLOCKED;
    }

    if (SOCKET_ERROR == sendto(cloudflare_sock, query, query_len, 0, (struct sockaddr*)&cloudflare_addr, sizeof(cloudflare_addr))) {
        return ERR_UPSTREAM_QUERY_FAILED;
    }

    struct sockaddr_in from;
    int from_len = sizeof(from);
    int n;
    while ((n = recvfrom(cloudflare_sock, reply, reply_size, 0, (struct sockaddr*)&from, &from_len)) == SOCKET_ERROR) {
        if (WSAGetLastError() != WSAEWOULDBLOCK) {
            return ERR_UPSTREAM_QUERY_FAILED;
        }
    }
    if (from.sin_addr.s_addr != cloudflare_addr.sin_addr.s_addr) {
        return ERR_UPSTREAM_QUERY_FAILED;
    }
    if (n < 2 || reply[0] != query[0] || reply[1] != query[1]) {
        return ERR_BAD_REPLY;
    }
    *reply_len = n;

    return ERR_OK;
}

static gpointer dns_server_run(gpointer data) {
    char query[4096], reply[4096];
    fd_set readfds;
    int reply_len; 

    while (g_atomic_int_get(&running)){
        FD_ZERO(&readfds);
        FD_SET(sockv4, &readfds);
        if (sockv6 != INVALID_SOCKET) FD_SET(sockv6, &readfds);
    
        struct timeval time_value;
        time_value.tv_sec = 1;
        time_value.tv_usec = 0;

        int select_err = select(0, &readfds, NULL, NULL, &time_value);
        if (select_err == 0) continue;
        if (select_err == SOCKET_ERROR) break;
        
        if (sockv4 != INVALID_SOCKET && FD_ISSET(sockv4, &readfds)) {
            struct sockaddr_storage client;
            int client_len = sizeof(client);
            int query_len = recvfrom(sockv4, query, sizeof(query), 0, (struct sockaddr*)&client, &client_len);
            if (query_len == SOCKET_ERROR) continue;

            if (dns_handle_query(query, query_len, reply, sizeof(reply), &reply_len) == ERR_OK) {
                sendto(sockv4, reply, reply_len, 0, (struct sockaddr*)&client, client_len);
            }
        }
        if (sockv6 != INVALID_SOCKET && FD_ISSET(sockv6, &readfds)) {
            struct sockaddr_storage client;
            int client_len = sizeof(client);
            int query_len = recvfrom(sockv6, query, sizeof(query), 0, (struct sockaddr*)&client, &client_len);
            if (query_len == SOCKET_ERROR) continue;

            if (dns_handle_query(query, query_len, reply, sizeof(reply), &reply_len) == ERR_OK) {
                sendto(sockv6, reply, reply_len, 0, (struct sockaddr*)&client, client_len);
            }
        }
    }

    return NULL;
}

ErrorEnum dns_server_start(bool ipv6_enabled){
    WSADATA wsadata;
    struct sockaddr_storage addrv4, addrv6;
    int addrv4_len, addrv6_len;

    IPStruct ip_v4;
    if (ip_parse("127.0.0.1:53", &ip_v4) != ERR_OK) return ERR_INVALID_FORMAT;

    IPStruct ip_v6;
    ip_v6.type = IP_TYPE_V6;
    memset(ip_v6.ip.ipv6.segments, 0, sizeof(ip_v6.ip.ipv6.segments));
    ip_v6.ip.ipv6.segments[7] = 1; // ::1 loopback
    ip_v6.ip.ipv6.port = 53;

    memset(&cloudflare_addr, 0, sizeof(cloudflare_addr));

    if (WSAStartup(MAKEWORD(2, 2), &wsadata) != 0) return ERR_WINSOCK_INIT_FAILED;

    sockv4 = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (ipv6_enabled) sockv6 = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
    cloudflare_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

    if (sockv4 == INVALID_SOCKET || (ipv6_enabled && sockv6 == INVALID_SOCKET) || cloudflare_sock == INVALID_SOCKET) {
        return dns_server_stop(ERR_SOCKET_CREATION_FAILED);
    }

    if (ip_struct_to_sockaddr(&ip_v4, &addrv4, &addrv4_len) != ERR_OK) {
        return dns_server_stop(ERR_INVALID_FORMAT);
    }

    int bind_v4 = bind(sockv4, (struct sockaddr*)&addrv4, addrv4_len);
    if (bind_v4 == SOCKET_ERROR) {
        return dns_server_stop(ERR_BIND_SOCKET_FAILED);
    }

    int set_cloudflare_sockopt = setsockopt(cloudflare_sock, SOL_SOCKET, SO_RCVTIMEO, (const char*)&(int){3000}, sizeof(int));
    if (set_cloudflare_sockopt == SOCKET_ERROR) {
        return dns_server_stop(ERR_SOCKET_CREATION_FAILED);
    }

    cloudflare_addr.sin_family = AF_INET;
    cloudflare_addr.sin_addr.S_un.S_addr = inet_addr("1.1.1.1");
    cloudflare_addr.sin_port = htons(53);

    if (ipv6_enabled) {
        if (ip_struct_to_sockaddr(&ip_v6, &addrv6, &addrv6_len) != ERR_OK) {
            return dns_server_stop(ERR_INVALID_FORMAT);
        }

        int bind_v6 = bind(sockv6, (struct sockaddr*)&addrv6, addrv6_len);
        if (bind_v6 == SOCKET_ERROR) {
            return dns_server_stop(ERR_BIND_SOCKET_FAILED);
        }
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

    if (sockv4 != INVALID_SOCKET) {closesocket(sockv4); sockv4 = INVALID_SOCKET;}
    if (sockv6 != INVALID_SOCKET) {closesocket(sockv6); sockv6 = INVALID_SOCKET;}
    if (cloudflare_sock != INVALID_SOCKET) {closesocket(cloudflare_sock); cloudflare_sock = INVALID_SOCKET;}
    if (WSACleanup() != 0) return ERR_WSACLEANUP_FAILED;
    return error;
}
