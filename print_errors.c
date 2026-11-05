#include <stdio.h>
#include "errors.h"
#include "print_errors.h"

void print_error(ErrorEnum error) {
    switch (error) {
        case ERR_OK:
            printf("No error\n");
            break;
        case ERR_FILE_NOT_FOUND:
            printf("File not found\n");
            break;
        case ERR_INVALID_FORMAT:
            printf("Invalid format\n");
            break;
        case ERR_DUPLICATE:
            printf("Already in the list\n");
            break;
        case ERR_NOT_FOUND:
            printf("Not found in the list\n");
            break;
        case ERR_LIST_FULL:
            printf("List is full\n");
            break;
        case ERR_ALLOC_FAILED:
            printf("Memory allocation failed\n");
            break;
        case ERR_WINSOCK_INIT_FAILED:
            printf("Failed to initialize Winsock\n");
            break;
        case ERR_SOCKET_CREATION_FAILED:
            printf("Failed to create socket\n");
            break;
        case ERR_BIND_FAILED:
            printf("Failed to bind socket\n");
            break;
        default:
            printf("Unknown error\n");
            break;
    }
}