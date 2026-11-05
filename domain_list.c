#include "domain_list.h"
#include "ip_domain.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Binary search for domain. Always sets *index to the position the
// domain is at (if found) or should be inserted at (if not).
static int find_slot(const DomainListStruct *list, const char *domain, int *index) {
    int lo = 0, hi = list->length;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        int cmp = strcmp(list->domains[mid], domain);
        if (cmp == 0) { *index = mid; return 1; }
        if (cmp < 0) lo = mid + 1;
        else hi = mid;
    }
    *index = lo;
    return 0;
}

ErrorEnum list_add(DomainListStruct *list, const char *domain) {
    char normalized[MAX_DOMAIN_SIZE];
    ErrorEnum err = url_to_domain(domain, normalized);
    if (err != ERR_OK) return err;

    int index;
    if (find_slot(list, normalized, &index)) return ERR_DUPLICATE;

    if (list->length >= list->capacity) {
        if (list->length >= MAX_LIST_SIZE) return ERR_LIST_FULL;
        int new_capacity = list->capacity == 0 ? 8 : list->capacity * 2;
        if (new_capacity > MAX_LIST_SIZE) new_capacity = MAX_LIST_SIZE;
        char **grown = realloc(list->domains, (size_t)new_capacity * sizeof(char *));
        if (grown == NULL) return ERR_ALLOC_FAILED; // original list->domains untouched
        list->domains = grown;
        list->capacity = new_capacity;
    }

    char *copy = malloc(strlen(normalized) + 1);
    if (copy == NULL) return ERR_ALLOC_FAILED;
    strcpy(copy, normalized);

    memmove(&list->domains[index + 1], &list->domains[index],
            (size_t)(list->length - index) * sizeof(char *));
    list->domains[index] = copy;
    list->length++;
    return ERR_OK;
}

ErrorEnum list_load(const char *path, DomainListTypeEnum type,
                     DomainListStruct *out, int *loaded_count, int *skipped_count) {
    out->length = 0;
    out->capacity = 0;
    out->domains = NULL;
    out->type = type;

    int loaded = 0, skipped = 0;
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        FILE *created = fopen(path, "w");
        if (created != NULL) fclose(created);
        if (loaded_count) *loaded_count = 0;
        if (skipped_count) *skipped_count = 0;
        return ERR_FILE_NOT_FOUND;
    }

    char line[MAX_DOMAIN_SIZE];
    while (fgets(line, sizeof(line), f) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '\0') continue; // blank line, not counted either way

        if (list_add(out, line) == ERR_OK) loaded++;
        else skipped++;
    }
    fclose(f);

    if (loaded_count) *loaded_count = loaded;
    if (skipped_count) *skipped_count = skipped;
    return ERR_OK;
}

ErrorEnum list_save(const DomainListStruct *list, const char *path) {
    FILE *f = fopen(path, "w");
    if (f == NULL) return ERR_FILE_NOT_FOUND;

    for (int i = 0; i < list->length; i++) {
        fprintf(f, "%s\n", list->domains[i]);
    }
    fclose(f);
    return ERR_OK;
}

int list_contains(const DomainListStruct *list, const char *domain) {
    char normalized[MAX_DOMAIN_SIZE];
    if (url_to_domain(domain, normalized) != ERR_OK) return 0;

    int index;
    return find_slot(list, normalized, &index);
}

ErrorEnum list_remove(DomainListStruct *list, const char *domain) {
    char normalized[MAX_DOMAIN_SIZE];
    ErrorEnum err = url_to_domain(domain, normalized);
    if (err != ERR_OK) return err;

    int index;
    if (!find_slot(list, normalized, &index)) return ERR_NOT_FOUND;

    free(list->domains[index]);
    memmove(&list->domains[index], &list->domains[index + 1],
            (size_t)(list->length - index - 1) * sizeof(char *));
    list->length--;
    return ERR_OK;
}

void list_free(DomainListStruct *list) {
    for (int i = 0; i < list->length; i++) {
        free(list->domains[i]);
    }
    free(list->domains);
    list->domains = NULL;
    list->length = 0;
    list->capacity = 0;
}
