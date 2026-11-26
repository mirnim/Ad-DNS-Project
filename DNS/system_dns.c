#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <objbase.h>
#include <glib.h>
#include "system_dns.h"

#define POWERSHELL_TIMEOUT_MS 60000

static gint dns_applied = 0;

// Runs ps_command in a hidden, elevated ("runas") PowerShell and waits.
static ErrorEnum run_elevated_powershell(const char *ps_command) {
    if (ps_command == NULL || ps_command[0] == '\0') return ERR_DNS_CONFIG_FAILED;

    // Any error inside the command makes PowerShell exit with 1, so a
    // failed Set-DnsClientServerAddress is reported instead of ignored.
    char *script = g_strdup_printf("$ErrorActionPreference = 'Stop'; try { %s } catch { exit 1 }; exit 0", ps_command);

    // -EncodedCommand takes the script as Base64 of UTF-16LE, so quotes,
    // '$', or Korean text in a custom command can't break the command line.
    glong utf16_len = 0;
    gunichar2 *utf16 = g_utf8_to_utf16(script, -1, NULL, &utf16_len, NULL);
    g_free(script);
    if (utf16 == NULL) return ERR_DNS_CONFIG_FAILED;
    gchar *b64 = g_base64_encode((const guchar *)utf16, (gsize)utf16_len * sizeof(gunichar2));
    g_free(utf16);

    char *params = g_strdup_printf("-NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -EncodedCommand %s", b64);
    g_free(b64);
    wchar_t *wparams = (wchar_t *)g_utf8_to_utf16(params, -1, NULL, NULL, NULL);
    g_free(params);
    if (wparams == NULL) return ERR_DNS_CONFIG_FAILED;

    // ShellExecuteEx may use COM internally; this may run on a worker thread.
    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    SHELLEXECUTEINFOW sei;
    ZeroMemory(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.lpVerb = L"runas";          // ask Windows for administrator rights (UAC prompt)
    sei.lpFile = L"powershell.exe";
    sei.lpParameters = wparams;
    sei.nShow = SW_HIDE;

    ErrorEnum result;
    if (!ShellExecuteExW(&sei)) {
        result = (GetLastError() == ERROR_CANCELLED) ? ERR_DNS_CONFIG_CANCELLED : ERR_DNS_CONFIG_FAILED;
    } else if (sei.hProcess == NULL) {
        result = ERR_DNS_CONFIG_FAILED;
    } else {
        DWORD wait = WaitForSingleObject(sei.hProcess, POWERSHELL_TIMEOUT_MS);
        DWORD exit_code = 1;
        if (wait == WAIT_OBJECT_0) GetExitCodeProcess(sei.hProcess, &exit_code);
        CloseHandle(sei.hProcess);
        result = (wait == WAIT_OBJECT_0 && exit_code == 0) ? ERR_OK : ERR_DNS_CONFIG_FAILED;
    }

    if (SUCCEEDED(com)) CoUninitialize();
    g_free(wparams);
    return result;
}

ErrorEnum system_dns_apply(const char *ps_command) {
    ErrorEnum err = run_elevated_powershell(ps_command);
    if (err == ERR_OK) g_atomic_int_set(&dns_applied, 1);
    return err;
}

ErrorEnum system_dns_reset(const char *ps_command) {
    ErrorEnum err = run_elevated_powershell(ps_command);
    if (err == ERR_OK) g_atomic_int_set(&dns_applied, 0);
    return err;
}

bool system_dns_is_applied(void) {
    return g_atomic_int_get(&dns_applied) != 0;
}
