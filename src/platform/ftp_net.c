#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "net/ftp.h"
#include "platform/ftp_net.h"
#include "platform/plat.h"

#ifdef __DJGPP__
#include <dpmi.h>
#include <stdarg.h>
#include <sys/nearptr.h>
#include <sys/movedata.h>
#include <sys/segments.h>
#include <tcp.h>

/* The pinned Watt-32 calls its print hook with this buffer just before
 * rundown and abort. At that point the original segment limits are
 * still available. Log only assertions, never protocol or packet data. */
extern char _watt_assert_buf[];

static int
report_watt_output(const char *format, ...)
{
    va_list args;
    const char *message;
    int written;

    va_start(args, format);
    if (strcmp(format, "%s\n") == 0) {
        message = va_arg(args, const char *);
        if (message == _watt_assert_buf) {
            plat_log("Watt-32 assertion DS=%04x limit=%08lx DJGPP limit=%08lx: %.*s",
                     (unsigned)_my_ds(), __dpmi_get_segment_limit(_my_ds()),
                     (unsigned long)(unsigned)__djgpp_selector_limit,
                     (int)strcspn(message, "\r\n"), message);
        }
        va_end(args);
        va_start(args, format);
    }
    written = vprintf(format, args);
    va_end(args);
    return written;
}

static int
ignore_watt_output(char c)
{
    return c;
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
        if (__dpmi_get_real_mode_interrupt_vector(vector, &handler) != 0)
            continue;
        addr = ((unsigned long)handler.segment << 4) + handler.offset16;
        if (addr == 0 || addr > 0xffff4UL)
            continue;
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
ftp_network_start(void)
{
    int err;
#ifdef __DJGPP__
    unsigned long started;
    int status;
    static int ready;
#endif

    err = ftp_network_probe();
#ifdef __DJGPP__
    if (!err && !ready) {
        started = plat_msec();
        putenv("WATT32-NOEXC=1");
        _watt_do_exit = 0;
        _outch = ignore_watt_output;
        status = sock_init();
        plat_log_step(started, "Watt-32 startup: error %d (%s)", status,
                      status ? sock_init_err(status) : "ok");
        if (status)
            return FTP_ERR_WATT;
        if (dns_timeout == 0)
            dns_timeout = FTP_CONNECT_TIMEOUT_SEC;
        _printf = report_watt_output;
        ready = 1;
    }
#endif
    return err;
}

const char *
ftp_network_error(void)
{
#ifdef __DJGPP__
    return "No DOS packet driver found.";
#else
    return "Cannot create a TCP socket.";
#endif
}
