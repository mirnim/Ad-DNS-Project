#ifndef DOMAIN_LIST_H
#define DOMAIN_LIST_H

#include "../Core/types.h"

// Reads domains from a newline-delimited file into *out (sorted, deduped
// via list_add). If the file doesn't exist, creates an empty one and
// returns ERR_FILE_NOT_FOUND. *out must be zero-initialized by the caller
// (or come from a prior list_free) before calling this.
// loaded_count/skipped_count may be NULL if the caller doesn't need them.
ErrorEnum list_load(const char *path, DomainListTypeEnum type,
                     DomainListStruct *out, int *loaded_count, int *skipped_count);

// Validates/normalizes domain (via url_to_domain) and inserts it into list
// in sorted order. Rejects duplicates. Grows list->domains by doubling
// capacity as needed, up to MAX_LIST_SIZE.
ErrorEnum list_add(DomainListStruct *list, const char *domain);

// Writes one domain per line to path.
ErrorEnum list_save(const DomainListStruct *list, const char *path);

// Normalizes domain (via url_to_domain) and binary-searches list for it.
// Returns 1 if present, 0 if absent or domain fails to normalize.
int list_contains(const DomainListStruct *list, const char *domain);

// Normalizes domain (via url_to_domain), finds it, frees its string and
// shifts later entries down to fill the gap. Returns ERR_NOT_FOUND if
// domain isn't in list.
ErrorEnum list_remove(DomainListStruct *list, const char *domain);

// Frees every domain string plus the domains array, and zeroes the struct.
void list_free(DomainListStruct *list);

#endif
