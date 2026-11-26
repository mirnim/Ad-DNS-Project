#include <stdio.h>
#include "errors.h"
#include "print_errors.h"
// 에러 출력 텍스트는 AI가 작성
const char *error_message(ErrorEnum error) {
    switch (error) {
        case ERR_OK:                     return "No error";
        case ERR_FILE_NOT_FOUND:         return "File not found";
        case ERR_INVALID_FORMAT:         return "Invalid format";
        case ERR_DUPLICATE:              return "Already in the list";
        case ERR_NOT_FOUND:              return "Not found in the list";
        case ERR_LIST_FULL:              return "List is full";
        case ERR_ALLOC_FAILED:           return "Memory allocation failed";
        case ERR_WINSOCK_INIT_FAILED:    return "Failed to initialize Winsock";
        case ERR_SOCKET_CREATION_FAILED: return "Failed to create socket";
        case ERR_WSACLEANUP_FAILED:      return "Failed to clean up Winsock";
        case ERR_BIND_SOCKET_FAILED:     return "Failed to bind socket (is port 53 already in use?)";
        case ERR_UPSTREAM_QUERY_FAILED:  return "Failed to query upstream DNS";
        case ERR_BAD_REPLY:              return "Bad reply from upstream DNS";
        case ERR_GUI_INIT_FAILED:        return "Failed to initialize GUI";
        case ERR_QUERY_BLOCKED:          return "Query blocked by filter";
        case ERR_DNS_CONFIG_CANCELLED:   return "Administrator permission was denied, so Windows DNS was not changed";
        case ERR_DNS_CONFIG_FAILED:      return "Failed to change Windows DNS settings (check the command in Settings)";
        default:                         return "Unknown error";
    }
}

void print_error(ErrorEnum error) {
    printf("%s\n", error_message(error));
    fflush(stdout); // show it right away even when stdout is a pipe (e.g. VS Code)
}
