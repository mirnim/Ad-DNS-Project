#ifndef APP_STATE_H
#define APP_STATE_H

#include "types.h"
#include <glib.h>

#define SETTINGS_PATH  "settings.txt"
#define BLACKLIST_PATH "blacklist.txt"
#define WHITELIST_PATH "whitelist.txt"
#define LOG_PATH       "log.txt"

// Settings/blacklist/whitelist are read by the DNS server thread on every
// query and written by the GUI thread whenever the user edits them, so
// every access (read or write) must hold g_state_mutex.
extern GMutex g_state_mutex;
extern Settings g_settings;
extern DomainListStruct g_blacklist;
extern DomainListStruct g_whitelist;

// Loads settings/blacklist/whitelist from disk (creating defaults for any
// file that doesn't exist yet) and opens the log file. Call once at
// startup before the DNS server thread or GUI touch shared state.
void app_state_init(void);

// Saves settings/blacklist/whitelist back to disk, closes the log file,
// and frees the lists. Call once at shutdown.
void app_state_save_and_free(void);

#endif
