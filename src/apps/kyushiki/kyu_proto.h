#ifndef KYU_PROTO_H
#define KYU_PROTO_H

/* WRP page, settings, names, and download rules. No graphics. */

#define KYU_HOST_N 128
#define KYU_URL_N 480
#define KYU_TYPE_N 16
#define KYU_STAT_N 80

enum {
    KYU_TYPE_AB8 = 0,
    KYU_TYPE_ABM,
    KYU_TYPE_ABM3,
    KYU_TYPE_GIF,
    KYU_TYPE_PNG,
    KYU_TYPE_JPEG,
    KYU_TYPE_COUNT
};

enum {
    KYU_COLOR_2P = 0,
    KYU_COLOR_2D,
    KYU_COLOR_2N,
    KYU_COLOR_16D,
    KYU_COLOR_16N,
    KYU_COLOR_216N,
    KYU_COLOR_256D,
    KYU_COLOR_COUNT
};

enum {
    KYU_ZOOM_07 = 0,
    KYU_ZOOM_08,
    KYU_ZOOM_09,
    KYU_ZOOM_10,
    KYU_ZOOM_11,
    KYU_ZOOM_12,
    KYU_ZOOM_13,
    KYU_ZOOM_COUNT
};

enum {
    KYU_ACT_NONE = 0,
    KYU_ACT_GO,
    KYU_ACT_BACK,
    KYU_ACT_STOP,
    KYU_ACT_RELOAD,
    KYU_ACT_CLICK,
    KYU_ACT_RECAPTURE,
    KYU_ACT_REFRESH
};

enum { KYU_KB_NONE = 0, KYU_KB_TEXT, KYU_KB_PASSWORD };

/* Idle: nothing to send. Park: the scroll or resize is still moving.
 * Recapture and slice are the request to send once the gesture has stopped. */
enum {
    KYU_VIEW_IDLE = 0,
    KYU_VIEW_RECAPTURE = 1,
    KYU_VIEW_SLICE = 2,
    KYU_VIEW_PARK = 3
};

/* Arrow, text cursor, and the progress arrow. No graphics types. */
enum { KYU_PTR_ARROW = 0, KYU_PTR_IBEAM = 1, KYU_PTR_PROGRESS = 2 };

typedef struct KyuSettings {
    char host[KYU_HOST_N];
    char download[KYU_HOST_N];
    int type;
    int colors;
    int zoom;
    int quality;
    int refresh;
} KyuSettings;

typedef struct KyuPage {
    char map[KYU_URL_N];
    char img[KYU_URL_N];
    char landed[KYU_URL_N];
    int total_h;
    int kb;
    int ok;
} KyuPage;

typedef struct KyuStats {
    int ready;
    char host[KYU_HOST_N];
    int action;
    char url[KYU_URL_N];
    char status[KYU_STAT_N];
    unsigned long time_ms;
    int type, colors, zoom, quality, refresh;
    int width, height;
    char page_url[KYU_URL_N];
    int page_h;
    char image[KYU_URL_N];
    char format[KYU_STAT_N];
    long image_bytes;
    int kb;
} KyuStats;

const char *kyu_type_label(int type);
const char *kyu_type_token(int type);
const char *kyu_type_accept(int type);
/* WRP encodes AB8, ABM, and ABM3 from a GIF capture. t= stays gif. */
const char *kyu_capture_type(int type);
/* ABM and ABM3 are produced only from a two-color GIF. */
int kyu_capture_colors(int type, int colors);
const char *kyu_color_name(int colors);
const char *kyu_zoom_name(int zoom);
const char *kyu_action_name(int action);
int kyu_type_is_jpeg(int type);
int kyu_colors_enabled(int type);
/* 1 when the page response is taking typed keys. */
int kyu_keys_allowed(int kb);
/* Form body k= for POST /keys. Empty text or a short buffer returns -1.
 * The dialog accepts KYU_KEYS_N characters. */
#define KYU_KEYS_N 255
#define KYU_KEYS_BODY_N (2 + KYU_KEYS_N * 3 + 1)
int kyu_keys_body(const char *text, char *out, int n);
/* Fold a /keys payload into the local echo. Printable bytes append.
 * Backspace deletes one. The newest characters stay when the buffer fills.
 * mask writes a star for each printable byte. */
void kyu_keys_echo(char *line, int cap, const char *sent, int mask);
/* Unsent /keys text. Printable bytes append. Backspace deletes an unsent
 * character, or is stored when there is nothing left to delete. */
void kyu_keys_push(char *pending, int cap, const char *text);
/* "Keyboard: " plus the echo. max_chars is the PC6x8 budget. A long echo
 * keeps the newest characters after "...". An empty echo clears out. */
void kyu_keys_status(const char *typed, int max_chars, char *out, int n);
/* held is 1 while a resize or a scrollbar thumb drag is still down. */
int kyu_plan_view(int held, int busy, int size_changed, int scroll_changed);
/* Milliseconds before that plan should run. A parked drag is shorter. */
unsigned kyu_view_delay(int action);
/* loading is 1 while a page or its picture is still being fetched.
 * on_address is 1 when the pointer is over the address field. */
int kyu_pointer(int loading, int on_address);
/* Detail text and bar counts for a /dl/ transfer. total 0 means the
 * length is not known. The bar total is then 1 and done stays 0. */
void kyu_download_meter(long now, long total, char *detail, int n, unsigned long *done,
                        unsigned long *bar_total);

enum {
    KYU_BAR_CLEAR = 0,
    KYU_BAR_DOWNLOADING,
    KYU_BAR_DONE,
    KYU_BAR_STOPPED,
    KYU_BAR_CANCELLED,
    KYU_BAR_FAILED
};

/* Downloading accepts transfer progress. Done accepts a formatted load time. */
void kyu_status_text(int phase, const char *detail, char *out, int n);

void kyu_settings_defaults(KyuSettings *s, int ncolors);
int kyu_refresh_ok(const char *text);
int kyu_settings_apply_line(KyuSettings *s, const char *key, const char *value);
int kyu_setting_format(const KyuSettings *s, const char *key, char *out, int n);

int kyu_origin(const char *host, char *out, int n);
int kyu_page_query(char *out, int n, const char *url, const char *fn, int w, int h,
                   const char *colors, const char *type, const char *zoom, int quality,
                   int jpeg);
int kyu_request_url(const char *host, const char *query, char *out, int n);
int kyu_resolve(const char *host, const char *ref, char *out, int n);
int kyu_click_url(const char *host, const char *map, int x, int y, char *out, int n);
int kyu_slice_url(const char *host, const char *img, int y, int h, char *out, int n);

void kyu_parse_page(const char *html, long n, KyuPage *page);
void kyu_disposition_name(const char *header, char *out, int n);
int kyu_clean_download_name(const char *raw, const char *dir, char *out, int n);
int kyu_save_download(const unsigned char *data, long nbytes, const char *download,
                      const char *raw_name, char *written, int written_n);

void kyu_stats_clear(KyuStats *st);
void kyu_stats_begin(KyuStats *st, const char *host, int action, const char *url,
                     const KyuSettings *set, int w, int h);
void kyu_stats_finish(KyuStats *st, const char *status, unsigned long ms,
                      const KyuPage *page, const char *format, long image_bytes);
int kyu_stats_ready(const KyuStats *st);
void kyu_stats_text(const KyuStats *st, const char *row, char *out, int n);

#endif
