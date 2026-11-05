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
        case ERR_WINSOCK_INIT_FAILED:
            printf("Failed to initialize Winsock\n");
            break;
        case ERR_SOCKET_CREATION_FAILED:
            printf("Failed to create socket\n");
            break;
        default:
            printf("Unknown error\n");
            break;
    }
}