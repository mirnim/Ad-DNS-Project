#include <stdlib.h>
#include "dns_server.h"
#include "../errors.h"
#include <windows.h>
#include <winsock2.h>
#pragma comment(lib,"Ws2_32.lib")

ErrorEnum dns_server_start(){
    WSADATA wsadata;
    SOCKET sockv4, sockv6;
    if (WSAStartup(MAKEWORD(2, 2), &wsadata) != 0) return ERR_WINSOCK_INIT_FAILED;
    else printf("WSAStartup succeeded\n");

    sockv4 = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockv6 = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);

    if (sockv4 == INVALID_SOCKET || sockv6 == INVALID_SOCKET) return ERR_SOCKET_CREATION_FAILED;

    WSACleanup();
    return ERR_OK;
}