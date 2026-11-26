#ifndef PRINT_ERRORS_H
#define PRINT_ERRORS_H

#include "errors.h"

// Human-readable text for an error code (for GUI labels, etc.).
const char *error_message(ErrorEnum error);

// Prints error_message(error) to stdout and flushes it.
void print_error(ErrorEnum error);

#endif