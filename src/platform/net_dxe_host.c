#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/dxe.h>
#include "net/ftp.h"
#include "platform/dxe.h"
#include "platform/net_dxe_host.h"
#include "platform/plat.h"
#include "shell/prefs.h"

/* Imported by the Mbed TLS port in CURL.DXE. */
time_t finder_tls_time(time_t *out);

time_t
finder_tls_time(time_t *out)
{
    PlatTimeZone zone;
    time_t now;

    zone = prefs_get_timezone();
    if (plat_utc_now(zone, &now) != 0) {
        now = (time_t)-1;
    }
    if (out != NULL) {
        *out = now;
    }
    return now;
}

/* Use link names for libc internals and data as well as functions. The
 * modules share Finder's errno, streams, DOS selectors and fd table. */
#define NET_EXPORT(name) extern_asm(name);
#include "platform/net_dxe_exports.h"
#undef NET_EXPORT

DXE_EXPORT_TABLE(g_net_exports)
#define NET_EXPORT(name) DXE_EXPORT_ASM(name)
#include "platform/net_dxe_exports.h"
#undef NET_EXPORT
DXE_EXPORT_END

int
net_dxe_open(const char *name, void *network, void **out)
{
    char file[32], path[PLAT_PATH_N];
    int rc;
    static int registered;

    *out = NULL;
    snprintf(file, sizeof(file), "MODULES/%s", name);
    if (!registered) {
        dlregsym(g_net_exports);
        registered = 1;
    }
    if (plat_sibling_path(file, path, sizeof(path)) != 0) {
        plat_log("Load module %s: error %d (invalid path)", file, DXE_BAD);
        rc = DXE_BAD;
    } else {
        rc = dxe_open_with_dependency(path, "NETWORK.DXE", network, out);
    }
    if (rc == DXE_OK) return 0;
    if (rc == DXE_NOMEM) return ENOMEM;
    return network == NULL ? FTP_ERR_NETWORK_MODULE : FTP_ERR_CURL_MODULE;
}

void
net_dxe_log_api_error(const char *name)
{
    plat_log("Load module %s: error %d (missing API)", name, DXE_BAD);
}
