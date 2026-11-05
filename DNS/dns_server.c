// winsock2.h must be included before windows.h
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "../errors.h"
#include "dns_server.h"
#include <string.h>
#include <stdbool.h>

SOCKET sockv4, sockv6, cloudflare_sock;

ErrorEnum dns_handle_query() {

    return ERR_OK;
}

ErrorEnum dns_server_run() {

    return ERR_OK;
}

ErrorEnum dns_server_start(bool ipv6_enabled){
    WSADATA wsadata;
    struct sockaddr_in addrv4, cloudflare_addr;
    struct sockaddr_in6 addrv6;
    memset(&addrv4, 0, sizeof(addrv4));
    memset(&cloudflare_addr, 0, sizeof(cloudflare_addr));
    memset(&addrv6, 0, sizeof(addrv6));

    if (WSAStartup(MAKEWORD(2, 2), &wsadata) != 0) return ERR_WINSOCK_INIT_FAILED;

    sockv4 = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (ipv6_enabled) sockv6 = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
    cloudflare_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

    if (sockv4 == INVALID_SOCKET || (ipv6_enabled && sockv6 == INVALID_SOCKET) || cloudflare_sock == INVALID_SOCKET) {
        if (sockv4 != INVALID_SOCKET) closesocket(sockv4);
        if (sockv6 != INVALID_SOCKET) closesocket(sockv6);
        if (cloudflare_sock != INVALID_SOCKET) closesocket(cloudflare_sock);
        WSACleanup();
        return ERR_SOCKET_CREATION_FAILED;
    }

    addrv4.sin_family = AF_INET;
    addrv4.sin_addr.S_un.S_addr = inet_addr("127.0.0.1");
    addrv4.sin_port = htons(53);

    int bind_v4 = bind(sockv4, (struct sockaddr*)&addrv4, sizeof(addrv4));
    if (bind_v4 == SOCKET_ERROR) {
        closesocket(sockv4);
        if (ipv6_enabled) closesocket(sockv6);
        WSACleanup();
        return ERR_BIND_SOCKET_FAILED;
    }
    
    int set_cloudflare_sockopt = setsockopt(cloudflare_sock, SOL_SOCKET, SO_RCVTIMEO, (const char*)&(int){3000}, sizeof(int));
    if (set_cloudflare_sockopt == SOCKET_ERROR) {
        closesocket(sockv4);
        if (ipv6_enabled) closesocket(sockv6);
        closesocket(cloudflare_sock);
        WSACleanup();
        return ERR_SOCKET_CREATION_FAILED;
    }
    
    cloudflare_addr.sin_family = AF_INET;
    cloudflare_addr.sin_addr.S_un.S_addr = inet_addr("1.1.1.1");
    cloudflare_addr.sin_port = htons(53);



    if (ipv6_enabled) {
        addrv6.sin6_family = AF_INET6;
        addrv6.sin6_addr = in6addr_loopback;
        addrv6.sin6_port = htons(53);

        int bind_v6 = bind(sockv6, (struct sockaddr*)&addrv6, sizeof(addrv6));
        if (bind_v6 == SOCKET_ERROR) {
            closesocket(sockv4);
            if (ipv6_enabled) closesocket(sockv6);
            if (cloudflare_sock != INVALID_SOCKET) closesocket(cloudflare_sock);    
            WSACleanup();
            return ERR_BIND_SOCKET_FAILED;
        }
    }

    return ERR_OK;
}

ErrorEnum dns_server_stop() {
    if (sockv4 != INVALID_SOCKET) closesocket(sockv4);
    if (sockv6 != INVALID_SOCKET) closesocket(sockv6);
    if (cloudflare_sock != INVALID_SOCKET) closesocket(cloudflare_sock);
    if (WSACleanup() != 0) return ERR_WSACLEANUP_FAILED;
    return ERR_OK;
}
