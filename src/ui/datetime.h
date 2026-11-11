#ifndef FINDER_DATETIME_H
#define FINDER_DATETIME_H

#define UI_DATE_FORMAT_N 6

/* Numeric dates stay ten characters wide in list columns. */
const char *ui_date_format_label(int format);
void ui_datetime_set(int hour12, int dateformat);
void ui_format_date(char *out, int n, int year, int month, int day);
void ui_format_time(char *out, int n, int hour, int minute, int second,
                    int seconds);
/* Local file dates; unknown timestamps display a dash. */
void ui_format_timestamp(unsigned long stamp, char *out, int n, int with_time);

#endif
