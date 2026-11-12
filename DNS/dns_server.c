#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "../errors.h"
#include "dns_server.h"
#include <string.h>
#include <stdbool.h>
#include <glib.h>

static SOCKET sockv4 = INVALID_SOCKET, sockv6 = INVALID_SOCKET, cloudflare_sock = INVALID_SOCKET;
static struct sockaddr_in cloudflare_addr;
static GThread *dns_thread = NULL;
static gint running = 0;

static ErrorEnum dns_handle_query(const char *query, int query_len, char *reply, int reply_size, int *reply_len) {
    if (query_len < 12) return ERR_INVALID_FORMAT;
    if (SOCKET_ERROR == sendto(cloudflare_sock, query, query_len, 0, (struct sockaddr*)&cloudflare_addr, sizeof(cloudflare_addr))) {
        return ERR_UPSTREAM_QUERY_FAILED;
    }

    struct sockaddr_in from;
    int from_len = sizeof(from);
    int n;
    while ((n = recvfrom(cloudflare_sock, reply, reply_size, 0, (struct sockaddr*)&from, &from_len)) == SOCKET_ERROR) {
        return ERR_UPSTREAM_QUERY_FAILED;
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
    (void)data;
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
    struct sockaddr_in addrv4;
    struct sockaddr_in6 addrv6;

    if (dns_thread) return ERR_OK;

    memset(&addrv4, 0, sizeof(addrv4));
    memset(&cloudflare_addr, 0, sizeof(cloudflare_addr));
    memset(&addrv6, 0, sizeof(addrv6));

    if (WSAStartup(MAKEWORD(2, 2), &wsadata) != 0) return ERR_WINSOCK_INIT_FAILED;

    sockv4 = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (ipv6_enabled) sockv6 = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
    cloudflare_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

    if (sockv4 == INVALID_SOCKET || (ipv6_enabled && sockv6 == INVALID_SOCKET) || cloudflare_sock == INVALID_SOCKET) {
        return dns_server_stop(ERR_SOCKET_CREATION_FAILED);
    }

    addrv4.sin_family = AF_INET;
    addrv4.sin_addr.S_un.S_addr = inet_addr("127.0.0.1");
    addrv4.sin_port = htons(53);

    int bind_v4 = bind(sockv4, (struct sockaddr*)&addrv4, sizeof(addrv4));
    if (bind_v4 == SOCKET_ERROR) {
        return dns_server_stop(ERR_BIND_SOCKET_FAILED);
    }
    
    int set_cloudflare_sockopt = setsockopt(cloudflare_sock, SOL_SOCKET, SO_RCVTIMEO, (const char*)&(int){3000}, sizeof(int));
    if (set_cloudflare_sockopt == SOCKET_ERROR) {
        return dns_server_stop(ERR_SOCKET_CREATION_FAILED);
    }
    
    cloudflare_addr.sin_family = AF_INET;
    cloudflare_addr.sin_addr.S_un.S_addr = inet_addr("1.0.0.1");
    cloudflare_addr.sin_port = htons(53);



    if (ipv6_enabled) {
        addrv6.sin6_family = AF_INET6;
        addrv6.sin6_addr = in6addr_loopback;
        addrv6.sin6_port = htons(53);

        int bind_v6 = bind(sockv6, (struct sockaddr*)&addrv6, sizeof(addrv6));
        if (bind_v6 == SOCKET_ERROR) {
            return dns_server_stop(ERR_BIND_SOCKET_FAILED);
        }
    }

    g_atomic_int_set(&running, 1);
    dns_thread = g_thread_new("dns", dns_server_run, NULL);
    return ERR_OK;
}

ErrorEnum dns_server_stop(ErrorEnum error) {
    if (!dns_thread) return error;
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
