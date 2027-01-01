#ifndef WRP_PROTO_H
#define WRP_PROTO_H

#include "apps/kyushiki/kyu_common.h"

#define KYU_HOST_N 128
#define KYU_URL_N 480
#define WRP_TYPE_N 16
#define WRP_STAT_N 80

enum {
    WRP_TYPE_AB8 = 0,
    WRP_TYPE_ABM,
    WRP_TYPE_ABM3,
    WRP_TYPE_GIF,
    WRP_TYPE_PNG,
    WRP_TYPE_JPEG,
    WRP_TYPE_COUNT
};

/* Each palette has the three WRP dither modes in menu order.
 * Settings store wire tokens, never the ordinal. */
enum { WRP_PALETTE_COUNT = 4, WRP_DITHER_COUNT = 3 };
enum {
    WRP_COLOR_2N,
    WRP_COLOR_2D,
    WRP_COLOR_2P,
    WRP_COLOR_16N,
    WRP_COLOR_16D,
    WRP_COLOR_16P,
    WRP_COLOR_216N,
    WRP_COLOR_216D,
    WRP_COLOR_216P,
    WRP_COLOR_256N,
    WRP_COLOR_256D,
    WRP_COLOR_256P,
    WRP_COLOR_COUNT
};

enum {
    WRP_ZOOM_07 = 0,
    WRP_ZOOM_08,
    WRP_ZOOM_09,
    WRP_ZOOM_10,
    WRP_ZOOM_11,
    WRP_ZOOM_12,
    WRP_ZOOM_13,
    WRP_ZOOM_COUNT
};

enum {
    WRP_ACT_NONE = 0,
    WRP_ACT_GO,
    WRP_ACT_BACK,
    WRP_ACT_STOP,
    WRP_ACT_RELOAD,
    WRP_ACT_CLICK,
    WRP_ACT_RECAPTURE,
    WRP_ACT_REFRESH
};

enum { WRP_KB_NONE = 0, WRP_KB_TEXT, WRP_KB_PASSWORD };

/* Idle: nothing to send. Park: the scroll or resize is still moving.
 * Recapture and slice are the request to send once the gesture has stopped. */
enum {
    WRP_VIEW_IDLE = 0,
    WRP_VIEW_RECAPTURE = 1,
    WRP_VIEW_SLICE = 2,
    WRP_VIEW_PARK = 3
};

typedef struct WrpSettings {
    char host[KYU_HOST_N];
    char download[KYU_HOST_N];
    int type;
    int colors;
    int zoom;
    int quality;
    int refresh;
} WrpSettings;

typedef struct WrpPage {
    char map[KYU_URL_N];
    char img[KYU_URL_N];
    char landed[KYU_URL_N];
    int url_clipped;
    int total_h;
    int kb;
    int ok;
} WrpPage;

typedef struct WrpStats {
    int ready;
    char host[KYU_HOST_N];
    int action;
    char url[KYU_URL_N];
    char status[WRP_STAT_N];
    unsigned long time_ms;
    int type, colors, zoom, quality, refresh;
    int width, height;
    char page_url[KYU_URL_N];
    int page_h;
    char image[KYU_URL_N];
    char format[WRP_STAT_N];
    long image_bytes;
    int kb;
} WrpStats;

const char *wrp_type_label(int type);
const char *wrp_type_token(int type);
const char *wrp_type_accept(int type);
/* WRP encodes AB8, ABM, and ABM3 from a GIF capture. t= stays gif. */
const char *wrp_capture_type(int type);
/* ABM and ABM3 are produced only from a two-color GIF. */
int wrp_capture_colors(int type, int colors);
const char *wrp_color_name(int colors);
const char *wrp_zoom_name(int zoom);
const char *wrp_action_name(int action);
int wrp_type_is_jpeg(int type);
int wrp_colors_enabled(int type);
/* 1 when the page response is taking typed keys. */
int wrp_keys_allowed(int kb);
/* Form body k= for POST /keys. Empty text or a short buffer returns -1.
 * The dialog accepts KYU_KEYS_N characters. */
#define KYU_KEYS_N 255
#define KYU_KEYS_BODY_N (2 + KYU_KEYS_N * 3 + 1)
int wrp_keys_body(const char *text, char *out, int n);
/* Fold a /keys payload into the local echo. Printable bytes append.
 * Backspace deletes one. The newest characters stay when the buffer fills.
 * mask writes a star for each printable byte. */
void wrp_keys_echo(char *line, int cap, const char *sent, int mask);
/* Unsent /keys text. Printable bytes append. Backspace deletes an unsent
 * character, or is stored when there is nothing left to delete. */
void wrp_keys_push(char *pending, int cap, const char *text);
/* "Keyboard: " plus the echo. max_chars is the PC6x8 budget. A long echo
 * keeps the newest characters after "...". An empty echo clears out. */
void wrp_keys_status(const char *typed, int max_chars, char *out, int n);
/* held is 1 while a resize or a scrollbar thumb drag is still down. */
int wrp_plan_view(int held, int busy, int size_changed, int scroll_changed);
/* Milliseconds before that plan should run. A parked drag is shorter. */
unsigned wrp_view_delay(int action);
void wrp_settings_defaults(WrpSettings *s, int ncolors);
int wrp_refresh_ok(const char *text);
int wrp_settings_apply_line(WrpSettings *s, const char *key, const char *value);
int wrp_setting_format(const WrpSettings *s, const char *key, char *out, int n);

int wrp_origin(const char *host, char *out, int n);
int wrp_page_query(char *out, int n, const char *url, const char *fn, int w, int h,
                   const char *colors, const char *type, const char *zoom, int quality,
                   int jpeg);
int wrp_request_url(const char *host, const char *query, char *out, int n);
int wrp_resolve(const char *host, const char *ref, char *out, int n);
int wrp_click_url(const char *host, const char *map, int x, int y, char *out, int n);
int wrp_slice_url(const char *host, const char *img, int y, int h, char *out, int n);

void wrp_parse_page(const char *html, long n, WrpPage *page);
void wrp_disposition_name(const char *header, char *out, int n);
void wrp_stats_clear(WrpStats *st);
void wrp_stats_begin(WrpStats *st, const char *host, int action, const char *url,
                     const WrpSettings *set, int w, int h);
void wrp_stats_finish(WrpStats *st, const char *status, unsigned long ms,
                      const WrpPage *page, const char *format, long image_bytes);
int wrp_stats_ready(const WrpStats *st);
void wrp_stats_text(const WrpStats *st, const char *row, char *out, int n);

#endif
