#ifndef ERRORS_H
#define ERRORS_H
typedef enum {
    ERR_OK = 0,
    ERR_FILE_NOT_FOUND,
    ERR_WINSOCK_INIT_FAILED,
    ERR_SOCKET_CREATION_FAILED,
    
} ErrorEnum;
#endif