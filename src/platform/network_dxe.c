#include <dpmi.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/nearptr.h>
#include <sys/segments.h>
#define WATT32_BUILD
#include <src/socket.h>
#include <tcp.h>
#include "net/ftp.h"
#include "platform/ftp_net.h"
#include "platform/plat.h"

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

/* Finder owns shutdown. A process atexit entry cannot point into a
 * module that may already have been unloaded. */
int __wrap_atexit(void (*handler)(void));

int
__wrap_atexit(void (*handler)(void))
{
    (void)handler;
    return 0;
}

static int
network_start(void)
{
    unsigned long started;
    int status;

    started = plat_msec();
    plat_log("Watt-32 startup begin");
    _watt_do_exit = 0;
    _outch = ignore_watt_output;
    status = sock_init();
    plat_log_step(started, "Watt-32 startup: error %d (%s)", status,
                  status ? sock_init_err(status) : "ok");
    if (status) return FTP_ERR_WATT;
    if (dns_timeout == 0) {
        dns_timeout = FTP_CONNECT_TIMEOUT_SEC;
    }
    _printf = report_watt_output;
    return 0;
}

static void
network_stop(void)
{
    unsigned long started;
    int fd;

    started = plat_msec();
    plat_log("Watt-32 shutdown begin");
    /* A normal TCP close can leave a descriptor in Watt-32's daemon
     * queue. Remove its DJGPP callback while the module is still loaded. */
    for (fd = SK_FIRST; fd < MAX_SOCKETS; fd++) {
        if (__FSEXT_get_function(fd) == _fsext_demux) {
            SOCK_DEL_FD(fd);
        }
    }
    sock_exit();
    plat_log_step(started, "Watt-32 shutdown: error 0 (ok)");
}

static void
network_read(NetworkInfo *info)
{
    const struct gate_entry *gateways;
    mac_address mac;
    BYTE mac_len;
    unsigned long started;
    int count, i, have_mac;

    started = plat_msec();
    have_mac =
        _eth_get_hwtype(NULL, &mac_len) && mac_len == sizeof(mac) && pkt_get_addr(&mac);
    if (have_mac) {
        snprintf(info->mac, sizeof(info->mac), "%02X:%02X:%02X:%02X:%02X:%02X",
                 (unsigned)mac[0], (unsigned)mac[1], (unsigned)mac[2], (unsigned)mac[3],
                 (unsigned)mac[4], (unsigned)mac[5]);
    }
    if (my_ip_addr) {
        _inet_ntoa(info->address, my_ip_addr);
        _inet_ntoa(info->mask, sin_mask);
    }
    count = _arp_gateways_get(&gateways);
    for (i = 0; i < count; i++) {
        if (gateways[i].mask == 0 && gateways[i].subnet == 0) {
            _inet_ntoa(info->gateway, gateways[i].gate_ip);
            break;
        }
    }
    for (i = 0; i < last_nameserver && i < MAX_NAMESERVERS
                && info->dns_count < NETWORK_DNS_MAX;
         i++) {
        if (def_nameservers[i]) {
            _inet_ntoa(info->dns[info->dns_count++], def_nameservers[i]);
        }
    }
    plat_log_step(
        started, "Watt-32 network info: MAC %s, IP %s, gateway %s, DNS servers %d",
        have_mac ? "available" : "unavailable", info->address[0] ? "set" : "unset",
        info->gateway[0] ? "set" : "unset", info->dns_count);
}

const NetworkApi finder_network_api = {network_start, network_stop, network_read};
