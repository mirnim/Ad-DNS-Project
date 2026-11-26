#include "app_state.h"
#include "../List/domain_list.h"
#include "../Settings/settings.h"
#include "../Log/record_log.h"
#include <stdio.h>

GMutex g_state_mutex;
Settings g_settings;
DomainListStruct g_blacklist;
DomainListStruct g_whitelist;

// Shipped with the app so common ad/tracking domains are blocked out of
// the box on a fresh install, before the user has added anything via the
// GUI. list_contains_domain_or_parent (query_filter.c) matches subdomains
// too, so e.g. "doubleclick.net" here also blocks "ad.doubleclick.net".
static const char *DEFAULT_BLACKLIST_DOMAINS[] = {
    "adnxs.com",
    "adservice.google.co.kr",
    "adservice.google.com",
    "adsrvr.org",
    "advertising.com",
    "amazon-adsystem.com",
    "app-measurement.com",
    "bluekai.com",
    "casalemedia.com",
    "criteo.com",
    "doubleclick.net",
    "google-analytics.com",
    "googleadservices.com",
    "googlesyndication.com",
    "googletagmanager.com",
    "googletagservices.com",
    "mathtag.com",
    "moatads.com",
    "openx.net",
    "outbrain.com",
    "pubmatic.com",
    "rlcdn.com",
    "rubiconproject.com",
    "scorecardresearch.com",
    "taboola.com",
};
#define DEFAULT_BLACKLIST_COUNT \
    (sizeof(DEFAULT_BLACKLIST_DOMAINS) / sizeof(DEFAULT_BLACKLIST_DOMAINS[0]))

// Fills g_blacklist with DEFAULT_BLACKLIST_DOMAINS and saves it to disk.
// Only called the first time the app ever runs (blacklist.txt didn't
// exist yet), so a blacklist the user has since edited is never
// overwritten by this.
static void seed_default_blacklist(void) {
    for (size_t i = 0; i < DEFAULT_BLACKLIST_COUNT; i++) {
        list_add(&g_blacklist, DEFAULT_BLACKLIST_DOMAINS[i]);
    }
    list_save(&g_blacklist, BLACKLIST_PATH);
}

void app_state_init(void) {
    g_mutex_init(&g_state_mutex);

    // settings_load/list_load already create a default file and return
    // ERR_FILE_NOT_FOUND the first time the app runs; that's expected,
    // not a failure, so its result isn't checked here (except for the
    // blacklist, where "didn't exist yet" is also the signal to seed it).
    settings_load(SETTINGS_PATH, &g_settings);
    ErrorEnum blacklist_result =
        list_load(BLACKLIST_PATH, DOMAIN_LIST_BLACK, &g_blacklist, NULL, NULL);
    list_load(WHITELIST_PATH, DOMAIN_LIST_WHITE, &g_whitelist, NULL, NULL);

    if (blacklist_result == ERR_FILE_NOT_FOUND) {
        seed_default_blacklist();
    }

    record_log_init(LOG_PATH);
}

void app_state_save_and_free(void) {
    g_mutex_lock(&g_state_mutex);
    settings_save(SETTINGS_PATH, &g_settings);
    list_save(&g_blacklist, BLACKLIST_PATH);
    list_save(&g_whitelist, WHITELIST_PATH);
    list_free(&g_blacklist);
    list_free(&g_whitelist);
    g_mutex_unlock(&g_state_mutex);

    record_log_close();
}
