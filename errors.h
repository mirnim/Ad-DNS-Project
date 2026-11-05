#ifndef ERRORS_H
#define ERRORS_H

// Single source of truth for every error code in the project. Keeping
// this in one file (instead of one enum per module) is what lets
// print_error() and every ErrorEnum-returning function share the same
// type without pulling in two incompatible typedefs of "ErrorEnum".
typedef enum {
    ERR_OK = 0,
    ERR_FILE_NOT_FOUND,
    ERR_INVALID_FORMAT,
    ERR_DUPLICATE,
    ERR_NOT_FOUND,
    ERR_LIST_FULL,
    ERR_ALLOC_FAILED,
    ERR_WINSOCK_INIT_FAILED,
    ERR_SOCKET_CREATION_FAILED,
    ERR_BIND_FAILED
} ErrorEnum;

#endif
