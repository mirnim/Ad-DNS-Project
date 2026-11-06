// winsock2.h must be included before windows.h
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "../errors.h"
#include "dns_server.h"
#include "../List/ip_domain.h"
#include <string.h>

SOCKET sockv4, sockv6;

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

ErrorEnum dns_handle_query() {

    return ERR_OK;
}

ErrorEnum dns_server_run() {

    return ERR_OK;
}

ErrorEnum dns_server_start(){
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

    if (WSAStartup(MAKEWORD(2, 2), &wsadata) != 0) return ERR_WINSOCK_INIT_FAILED;

    sockv4 = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockv6 = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);

    if (sockv4 == INVALID_SOCKET || sockv6 == INVALID_SOCKET) {
        if (sockv4 != INVALID_SOCKET) closesocket(sockv4);
        if (sockv6 != INVALID_SOCKET) closesocket(sockv6);
        WSACleanup();
        return ERR_SOCKET_CREATION_FAILED;
    }

    if (ip_struct_to_sockaddr(&ip_v4, &addrv4, &addrv4_len) != ERR_OK ||
        ip_struct_to_sockaddr(&ip_v6, &addrv6, &addrv6_len) != ERR_OK) {
        closesocket(sockv4);
        closesocket(sockv6);
        WSACleanup();
        return ERR_INVALID_FORMAT;
    }

    int bind_v4 = bind(sockv4, (struct sockaddr*)&addrv4, addrv4_len);
    if (bind_v4 == SOCKET_ERROR) {
        closesocket(sockv4);
        closesocket(sockv6);
        WSACleanup();
        return ERR_BIND_SOCKET_FAILED;
    }

    int bind_v6 = bind(sockv6, (struct sockaddr*)&addrv6, addrv6_len);
    if (bind_v6 == SOCKET_ERROR) {
        closesocket(sockv4);
        closesocket(sockv6);
        WSACleanup();
        return ERR_BIND_SOCKET_FAILED;
    }

    return ERR_OK;
}

ErrorEnum dns_server_stop() {
    closesocket(sockv4);
    closesocket(sockv6);
    if (WSACleanup() != 0) {
        return ERR_WSACLEANUP_FAILED;
    }
    return ERR_OK;
}
