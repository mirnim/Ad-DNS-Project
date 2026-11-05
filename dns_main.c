// winsock2.h must be included before windows.h
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "dns_main.h"

// Note: "#pragma comment(lib, ...)" only works with MSVC.
// With gcc (MSYS2), Winsock is linked via -lws2_32 in the Makefile.

#ifndef DNS_PORT
#define DNS_PORT 53 // override for testing with e.g. -DDNS_PORT=5300
#endif
#define BUFFER_SIZE 512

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

#define DNS_TYPE_A  1
#define DNS_CLASS_IN 1

// Skips a (possibly compressed) domain name.
// Returns a pointer just past the name, or NULL if it runs past `end`.
static unsigned char* skip_name(unsigned char* reader, unsigned char* end) {
    while (reader < end) {
        unsigned char len = *reader;
        if (len == 0) {
            return reader + 1;
        }
        // Check for DNS pointer compression (0xC0)
        if ((len & 0xC0) == 0xC0) {
            return (reader + 2 <= end) ? reader + 2 : NULL;
        }
        reader += len + 1;
    }
    return NULL;
}

int dns_main(void) {
    WSADATA wsaData;
    SOCKET server_socket = INVALID_SOCKET;
    struct sockaddr_in server_addr, client_addr;
    unsigned char buffer[BUFFER_SIZE];

    // 1. Initialize Winsock
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        printf("Winsock initialization failed. Error: %d\n", WSAGetLastError());
        return 1;
    }

    // 2. Create UDP Socket
    server_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (server_socket == INVALID_SOCKET) {
        printf("Socket creation failed. Error: %d\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }

    // 3. Bind to Port 53
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(DNS_PORT);

    if (bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) == SOCKET_ERROR) {
        printf("Bind failed. Error: %d\nRun as Administrator if port 53 is blocked.\n", WSAGetLastError());
        closesocket(server_socket);
        WSACleanup();
        return 1;
    }

    printf("DNS Server is listening on port %d...\n", DNS_PORT);
    fflush(stdout);

    // 4. Main Server Loop
    while (1) {
        int client_addr_len = sizeof(client_addr); // must be reset every call
        int bytes_received = recvfrom(server_socket, (char*)buffer, BUFFER_SIZE, 0,
                                      (struct sockaddr*)&client_addr, &client_addr_len);

        if (bytes_received == SOCKET_ERROR) {
            printf("Receive failed. Error: %d\n", WSAGetLastError());
            continue;
        }

        if (bytes_received < (int)sizeof(struct DNS_HEADER)) continue;

        unsigned char *end = buffer + bytes_received;
        struct DNS_HEADER *header = (struct DNS_HEADER*)buffer;

        // Only handle standard queries with exactly one question
        if ((ntohs(header->flags) & DNS_FLAG_QR) || ntohs(header->q_count) != 1) continue;

        // Locate the end of the Question section
        unsigned char *reader = skip_name(buffer + sizeof(struct DNS_HEADER), end);
        if (reader == NULL || reader + 4 > end) continue;

        unsigned short qtype  = (unsigned short)((reader[0] << 8) | reader[1]);
        unsigned short qclass = (unsigned short)((reader[2] << 8) | reader[3]);
        reader += 4; // Jump past QTYPE (2 bytes) and QCLASS (2 bytes)

        // 5. Construct DNS Response (reusing the request buffer)
        unsigned short req_flags = ntohs(header->flags);
        unsigned short res_flags = DNS_FLAG_QR | DNS_FLAG_AA
                                 | (req_flags & DNS_MASK_OPCODE)
                                 | (req_flags & DNS_FLAG_RD); // RA = 0, RCODE = 0
        header->flags      = htons(res_flags);
        header->auth_count = 0;
        header->add_count  = 0; // drop any EDNS/OPT record from the request
        header->ans_count  = 0;

        // Only answer A/IN queries; anything else (e.g. AAAA) gets an empty answer
        if (qtype == DNS_TYPE_A && qclass == DNS_CLASS_IN) {
            if (reader + 16 > buffer + BUFFER_SIZE) continue; // answer won't fit
            header->ans_count = htons(1);

            // Name: Use pointer compression to reference the question string (offset 12)
            *reader++ = 0xC0;
            *reader++ = 0x0C;

            // Type: A record (0x0001), Class: IN (0x0001)
            *reader++ = 0x00; *reader++ = 0x01;
            *reader++ = 0x00; *reader++ = 0x01;

            // TTL: 60 seconds (0x0000003C)
            *reader++ = 0x00; *reader++ = 0x00; *reader++ = 0x00; *reader++ = 0x3C;

            // Data Length: 4 bytes for IPv4
            *reader++ = 0x00; *reader++ = 0x04;

            // Resolved IP address data: Hardcoded to loopback 127.0.0.1
            *reader++ = 127; *reader++ = 0; *reader++ = 0; *reader++ = 1;
        }

        int response_len = (int)(reader - buffer);

        // 6. Send Response back to client
        sendto(server_socket, (char*)buffer, response_len, 0,
               (struct sockaddr*)&client_addr, client_addr_len);
    }

    // Cleanup
    closesocket(server_socket);
    WSACleanup();
    return 0;
}
