/* Platform hooks compiled into the DOS Mbed TLS build. */
#include <cpuid.h>
#include <fcntl.h>
#include <io.h>
#include <libc/getdinfo.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
#include <mbedtls/entropy.h>
#include <mbedtls/platform_time.h>
#include <mbedtls/platform_util.h>

int mbedtls_hardware_poll(void *data, unsigned char *out, size_t len, size_t *used);

static size_t
cpu_random(unsigned char *out, size_t len)
{
    unsigned int ax, bx, cx, dx, value;
    unsigned char ready;
    size_t n, count;
    int attempt;

    if (!__get_cpuid(1, &ax, &bx, &cx, &dx) || !(cx & bit_RDRND)) return 0;
    for (n = 0; n < len; n += count) {
        ready = 0;
        for (attempt = 0; attempt < 10 && !ready; attempt++) {
            __asm__ volatile("rdrand %0; setc %1" : "=r"(value), "=qm"(ready));
        }
        if (!ready) return n;
        count = len - n < sizeof(value) ? len - n : sizeof(value);
        memcpy(out + n, &value, count);
    }
    return n;
}

int
mbedtls_hardware_poll(void *data, unsigned char *out, size_t len, size_t *used)
{
    const char *guest;
    int fd, n;
    short device_info;

    (void)data;
    *used = cpu_random(out, len);
    if (*used == len) return 0;
    guest = getenv("FINDER_ENTROPY");
    if (guest != NULL && strcmp(guest, "HOST") == 0) {
        fd = open("C:/FINDRNG.BIN", O_RDONLY | O_BINARY);
    } else {
        fd = open("/dev/urandom$", O_RDONLY | O_BINARY);
        if (fd >= 0) {
            /* DJGPP's isatty also requires the DOS console input and output bits. */
            device_info = _get_dev_info(fd);
            if (device_info == -1 || !(device_info & _DEV_CDEV)) {
                close(fd);
                fd = -1;
            }
        }
    }
    if (fd < 0) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    while (*used < len) {
        n = read(fd, out + *used, len - *used);
        if (n <= 0) break;
        *used += n;
    }
    close(fd);
    return *used == len ? 0 : MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
}

struct tm *
mbedtls_platform_gmtime_r(const mbedtls_time_t *stamp, struct tm *result)
{
    if (*stamp == (mbedtls_time_t)-1) return NULL;
    return gmtime_r(stamp, result);
}

mbedtls_ms_time_t
mbedtls_ms_time(void)
{
    struct timeval now;

    if (gettimeofday(&now, NULL) != 0) return (mbedtls_ms_time_t)time(NULL) * 1000;
    return (mbedtls_ms_time_t)now.tv_sec * 1000 + now.tv_usec / 1000;
}
