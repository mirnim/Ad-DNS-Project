#ifndef SETTINGS_H
#define SETTINGS_H

#include "../Core/types.h"

// Reads "key=value" lines (upstream, local, enabled) from path into *out.
// If the file doesn't exist, writes a default one (upstream=8.8.8.8:53,
// local=127.0.0.1:53, enabled=1) and returns ERR_FILE_NOT_FOUND, with *out
// set to those defaults. Returns ERR_INVALID_FORMAT if the file exists but
// a key is missing or malformed; *out is left untouched in that case.
ErrorEnum settings_load(const char *path, Settings *out);

// Writes upstream/local/enabled as three "key=value" lines to path.
ErrorEnum settings_save(const char *path, const Settings *s);

// Validates addr_text with ip_parse and, only on success, overwrites
// s->upstream. On failure s is left untouched.
ErrorEnum settings_set_upstream(Settings *s, const char *addr_text);

#endif
