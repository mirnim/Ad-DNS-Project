#include "app_state.h"
#include "../List/domain_list.h"
#include "../Settings/settings.h"
#include "../Log/record_log.h"
#include <stdio.h>

GMutex g_state_mutex;
Settings g_settings;
DomainListStruct g_blacklist;
DomainListStruct g_whitelist;

void app_state_init(void) {
    g_mutex_init(&g_state_mutex);

    // settings_load/list_load already create a default file and return
    // ERR_FILE_NOT_FOUND the first time the app runs; that's expected,
    // not a failure, so its result isn't checked here.
    settings_load(SETTINGS_PATH, &g_settings);
    list_load(BLACKLIST_PATH, DOMAIN_LIST_BLACK, &g_blacklist, NULL, NULL);
    list_load(WHITELIST_PATH, DOMAIN_LIST_WHITE, &g_whitelist, NULL, NULL);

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
