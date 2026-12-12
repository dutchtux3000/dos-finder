#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "net/ftp.h"
#include "platform/ftp_net.h"
#include "platform/plat.h"

#ifdef __DJGPP__
#include <dpmi.h>
#include <sys/movedata.h>
#include "platform/dxe.h"
#include "platform/net_dxe_host.h"

static int g_network_refs;
static void *g_network_image;
static const NetworkApi *g_network_api;

static void
network_unload(void)
{
    if (g_network_api != NULL) {
        g_network_api->stop();
    }
    dxe_close(g_network_image);
    g_network_image = NULL;
    g_network_api = NULL;
}

#else
#include <sys/socket.h>
#include <unistd.h>
#endif

int
ftp_network_probe(void)
{
    unsigned long started;
    int err;
#ifdef __DJGPP__
    int vector;
    unsigned long addr;
    char signature[8];
    __dpmi_raddr handler;
#else
    int fd;
#endif

    started = plat_msec();
    err = FTP_ERR_NETWORK;
#ifdef __DJGPP__
    for (vector = 0x60; vector <= 0x80; vector++) {
        if (__dpmi_get_real_mode_interrupt_vector(vector, &handler) != 0) continue;
        addr = ((unsigned long)handler.segment << 4) + handler.offset16;
        if (addr == 0 || addr > 0xffff4UL) continue;
        dosmemget(addr + 3, sizeof(signature), signature);
        if (memcmp(signature, "PKT DRVR", sizeof(signature)) == 0) {
            err = 0;
            break;
        }
    }
#else
    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd >= 0) {
        close(fd);
        err = 0;
    } else {
        plat_log("TCP socket probe: error %d (%s)", errno, strerror(errno));
    }
#endif
    plat_log_step(started, "network probe: error %d (%s)", err,
                  err ? ftp_network_error() : "ok");
    return err;
}

int
ftp_network_acquire(void)
{
    int err;
#ifdef __DJGPP__
    static int exit_registered;

    if (g_network_refs != 0) {
        g_network_refs++;
        return 0;
    }
#endif
    err = ftp_network_probe();
    if (err) return err;
#ifdef __DJGPP__
    if (!exit_registered) {
        /* The pinned DJGPP libc can use an uninitialized GMT offset when
         * TZ and zoneinfo are both absent. Give it the intended default
         * explicitly so TLS validates against the DOS clock. */
        if (getenv("TZ") == NULL && putenv("TZ=GMT0") != 0) return ENOMEM;
        /* Keep Watt-32 from replacing Finder's exception handlers. */
        if (putenv("WATT32-NOEXC=1") != 0 || atexit(network_unload) != 0) return ENOMEM;
        exit_registered = 1;
    }
    err = net_dxe_open("NETWORK.DXE", NULL, &g_network_image);
    if (err) return err;
    g_network_api = dxe_sym(g_network_image, "_finder_network_api");
    if (g_network_api == NULL) {
        net_dxe_log_api_error("NETWORK.DXE");
        network_unload();
        return FTP_ERR_NETWORK_MODULE;
    }
    err = g_network_api->start();
    if (err) {
        network_unload();
        return err;
    }
    g_network_refs = 1;
#endif
    return 0;
}

void
ftp_network_release(void)
{
#ifdef __DJGPP__
    if (g_network_refs != 0 && --g_network_refs == 0) {
        network_unload();
    }
#endif
}

#ifdef __DJGPP__
void *
ftp_network_image(void)
{
    return g_network_image;
}
#endif

const char *
ftp_network_error(void)
{
#ifdef __DJGPP__
    return "No DOS packet driver found.";
#else
    return "Cannot create a TCP socket.";
#endif
}

const char *
network_info_read(NetworkInfo *info, int *held)
{
#ifdef __DJGPP__
    int err;
#endif

    memset(info, 0, sizeof(*info));
#ifdef __DJGPP__
    if (!*held) {
        err = ftp_network_acquire();
        if (err == FTP_ERR_NETWORK) return ftp_network_error();
        if (err == FTP_ERR_WATT) return "Watt-32 startup failed. Check WATTCP.CFG.";
        if (err == FTP_ERR_NETWORK_MODULE) return "Cannot load MODULES\\NETWORK.DXE.";
        if (err) return fs_err_text(err);
        *held = 1;
    }
    g_network_api->read(info);
    return NULL;
#else
    (void)held;
    return "Network information is unavailable.";
#endif
}
