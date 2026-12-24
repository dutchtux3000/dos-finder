#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "platform/plat.h"
#include "platform/timezone.h"

typedef struct {
    int minutes;
    const char *id, *label;
} OffsetChoice;

/* Numeric choices presented by Settings. */
static const OffsetChoice offset_choices[] = {
    {0, "system", "System default"}, {-720, "-12:00", "UTC -12:00"},
    {-660, "-11:00", "UTC -11:00"},  {-600, "-10:00", "UTC -10:00"},
    {-570, "-09:30", "UTC -09:30"},  {-540, "-09:00", "UTC -09:00"},
    {-480, "-08:00", "UTC -08:00"},  {-420, "-07:00", "UTC -07:00"},
    {-360, "-06:00", "UTC -06:00"},  {-300, "-05:00", "UTC -05:00"},
    {-240, "-04:00", "UTC -04:00"},  {-210, "-03:30", "UTC -03:30"},
    {-180, "-03:00", "UTC -03:00"},  {-120, "-02:00", "UTC -02:00"},
    {-60, "-01:00", "UTC -01:00"},   {0, "+00:00", "UTC +00:00"},
    {60, "+01:00", "UTC +01:00"},    {120, "+02:00", "UTC +02:00"},
    {180, "+03:00", "UTC +03:00"},   {210, "+03:30", "UTC +03:30"},
    {240, "+04:00", "UTC +04:00"},   {270, "+04:30", "UTC +04:30"},
    {300, "+05:00", "UTC +05:00"},   {330, "+05:30", "UTC +05:30"},
    {345, "+05:45", "UTC +05:45"},   {360, "+06:00", "UTC +06:00"},
    {390, "+06:30", "UTC +06:30"},   {420, "+07:00", "UTC +07:00"},
    {480, "+08:00", "UTC +08:00"},   {525, "+08:45", "UTC +08:45"},
    {540, "+09:00", "UTC +09:00"},   {570, "+09:30", "UTC +09:30"},
    {600, "+10:00", "UTC +10:00"},   {630, "+10:30", "UTC +10:30"},
    {660, "+11:00", "UTC +11:00"},   {720, "+12:00", "UTC +12:00"},
    {765, "+12:45", "UTC +12:45"},   {780, "+13:00", "UTC +13:00"},
    {840, "+14:00", "UTC +14:00"},
};

int
plat_timezone_count(void)
{
    return sizeof(offset_choices) / sizeof(offset_choices[0]);
}

const char *
plat_timezone_id(PlatTimeZone zone)
{
    if (zone < 0 || zone >= plat_timezone_count())
        return offset_choices[PLAT_ZONE_SYSTEM].id;
    return offset_choices[zone].id;
}

PlatTimeZone
plat_timezone_find(const char *id)
{
    PlatTimeZone zone;

    for (zone = PLAT_ZONE_SYSTEM + 1; zone < plat_timezone_count(); zone++) {
        if (strcmp(offset_choices[zone].id, id) == 0) return zone;
    }
    return PLAT_ZONE_SYSTEM;
}

const char *
plat_timezone_label(PlatTimeZone zone)
{
    if (zone < 0 || zone >= plat_timezone_count())
        return offset_choices[PLAT_ZONE_SYSTEM].label;
    return offset_choices[zone].label;
}

static int
month_days(int year, int month)
{
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

    if (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0)) {
        return 29;
    }
    return days[month - 1];
}

/* Whole days since 1970-01-01. The division terms count leap years. */
static long
calendar_days(int year, int month, int day)
{
    int m;
    const long base = 1969;
    long prior, days;

    prior = year - 1;
    days = 365 * (prior - base) + (prior / 4 - base / 4) - (prior / 100 - base / 100)
           + (prior / 400 - base / 400);
    for (m = 1; m < month; m++) {
        days += month_days(year, m);
    }
    return days + day - 1;
}

int
plat_timezone_to_utc(PlatTimeZone zone, const struct tm *local, time_t *utc)
{
    int year, month;
    int64_t stamp;
    time_t converted;

    if (zone <= PLAT_ZONE_SYSTEM || zone >= plat_timezone_count()) return -1;
    if (local->tm_year < 70 || local->tm_year > 8099 || local->tm_mon < 0
        || local->tm_mon > 11 || local->tm_hour < 0 || local->tm_hour > 23
        || local->tm_min < 0 || local->tm_min > 59 || local->tm_sec < 0
        || local->tm_sec > 59) {
        return -1;
    }
    year = local->tm_year + 1900;
    month = local->tm_mon + 1;
    if (local->tm_mday < 1 || local->tm_mday > month_days(year, month)) return -1;

    stamp = (int64_t)calendar_days(year, month, local->tm_mday) * 86400
            + local->tm_hour * 3600L + local->tm_min * 60L + local->tm_sec;
    stamp -= offset_choices[zone].minutes * 60L;
    if (stamp < 0 || stamp >= UINT32_MAX) return -1;
    converted = (time_t)stamp;
    if ((int64_t)converted != stamp || converted == (time_t)-1) return -1;
    *utc = converted;
    return 0;
}

int
plat_utc_now(PlatTimeZone zone, time_t *utc)
{
#ifdef __DJGPP__
    struct tm local = {0};
    const char *tz;

    tz = getenv("TZ");
    if (zone != PLAT_ZONE_SYSTEM || tz == NULL || *tz == '\0') {
        if (plat_local_now(&local.tm_year, &local.tm_mon, &local.tm_mday,
                           &local.tm_hour, &local.tm_min, &local.tm_sec, NULL)
            != 0) {
            return -1;
        }
        local.tm_year -= 1900;
        local.tm_mon--;
        if (zone == PLAT_ZONE_SYSTEM) {
            zone = plat_timezone_find("+00:00");
        }
        return plat_timezone_to_utc(zone, &local, utc);
    }
#else
    (void)zone;
#endif
    *utc = time(NULL);
    return *utc == (time_t)-1 ? -1 : 0;
}
