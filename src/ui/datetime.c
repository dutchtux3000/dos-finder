#include <stdio.h>
#include <time.h>
#include "ui/datetime.h"

static int g_hour12, g_dateformat;
static const char *k_dates[UI_DATE_FORMAT_N] = {
    "DD-MM-YYYY", "DD/MM/YYYY", "MM/DD/YYYY", "YYYY-MM-DD", "DD.MM.YYYY", "YYYY/MM/DD"};

const char *
ui_date_format_label(int format)
{
    return k_dates[format >= 0 && format < UI_DATE_FORMAT_N ? format : 0];
}

void
ui_datetime_set(int hour12, int dateformat)
{
    g_hour12 = hour12 != 0;
    g_dateformat = dateformat >= 0 && dateformat < UI_DATE_FORMAT_N ? dateformat : 0;
}

void
ui_format_date(char *out, int n, int year, int month, int day)
{
    if (n < 1 || out == NULL) return;
    switch (g_dateformat) {
    case 1:
        snprintf(out, (size_t)n, "%02d/%02d/%04d", day, month, year);
        break;
    case 2:
        snprintf(out, (size_t)n, "%02d/%02d/%04d", month, day, year);
        break;
    case 3:
        snprintf(out, (size_t)n, "%04d-%02d-%02d", year, month, day);
        break;
    case 4:
        snprintf(out, (size_t)n, "%02d.%02d.%04d", day, month, year);
        break;
    case 5:
        snprintf(out, (size_t)n, "%04d/%02d/%02d", year, month, day);
        break;
    default:
        snprintf(out, (size_t)n, "%02d-%02d-%04d", day, month, year);
        break;
    }
}

void
ui_format_time(char *out, int n, int hour, int minute, int second, int seconds)
{
    int shown;
    const char *suffix;

    if (n < 1 || out == NULL) return;
    shown = hour;
    suffix = "";
    if (g_hour12) {
        shown = hour % 12;
        if (shown == 0) {
            shown = 12;
        }
        suffix = hour < 12 ? " AM" : " PM";
    }
    if (seconds) {
        snprintf(out, (size_t)n, "%02d:%02d:%02d%s", shown, minute, second, suffix);
    } else {
        snprintf(out, (size_t)n, "%02d:%02d%s", shown, minute, suffix);
    }
}

void
ui_format_timestamp(unsigned long stamp, char *out, int n, int with_time)
{
    time_t t;
    struct tm *parts;
    char date[24], clock[24];

    if (n < 1 || out == NULL) return;
    t = (time_t)stamp;
    parts = stamp != 0 ? localtime(&t) : NULL;
    if (parts == NULL) {
        snprintf(out, (size_t)n, "-");
        return;
    }
    ui_format_date(date, sizeof(date), parts->tm_year + 1900, parts->tm_mon + 1,
                   parts->tm_mday);
    if (with_time) {
        ui_format_time(clock, sizeof(clock), parts->tm_hour, parts->tm_min, 0, 0);
        snprintf(out, (size_t)n, "%s, %s", date, clock);
    } else {
        snprintf(out, (size_t)n, "%s", date);
    }
}
