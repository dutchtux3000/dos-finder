#ifndef PRP_PROTO_H
#define PRP_PROTO_H

#include <stddef.h>
#include <stdint.h>

#define PRP_TEXT_MAX (256u * 1024u)
#define PRP_SELECTION_MAX (1024u * 1024u)
#define PRP_IMAGE_MAX (4u * 1024u * 1024u)
#define PRP_LINE_N 1024
#define PRP_SCALE_N 16
#define PRP_ENDPOINT_N 144
#define PRP_PAGE_LIMIT 8
#define PRP_WIDTH_MAX 1920
#define PRP_HEIGHT_MAX 1080

enum { PRP_PNG = 1, PRP_JPEG = 2, PRP_GIF = 4 };

enum {
    PRP_F_SCROLL = 1,
    PRP_F_MULTIPAGE = 2,
    PRP_F_PARTIAL = 4,
    PRP_F_RESUME = 8,
    PRP_F_SEARCH = 16,
    PRP_F_UPDATES = 32,
    PRP_F_NEWPAGE = 64,
    PRP_F_AUTH = 128,
    PRP_F_UPLOAD = 256,
    PRP_F_SELECTION = 512,
    PRP_F_ALL = 1023
};

typedef enum { PRP_ALLOW, PRP_BLOCK, PRP_SAMEPAGE } PrpPopup;

enum { PRP_SHIFT = 1, PRP_CTRL = 2, PRP_ALT = 4, PRP_META = 8 };

typedef enum {
    PRP_UNKNOWN,
    PRP_SESSION,
    PRP_FEATURES,
    PRP_FORMATS,
    PRP_PAGE,
    PRP_TITLE,
    PRP_HISTORY,
    PRP_SIZE,
    PRP_FRAME,
    PRP_MAP,
    PRP_AREA,
    PRP_FOCUS,
    PRP_SELECTION,
    PRP_TEXT,
    PRP_STATUS,
    PRP_DOWNLOAD,
    PRP_MATCH,
    PRP_NOMATCH,
    PRP_CHANGED,
    PRP_AUTHREQ,
    PRP_UPLOAD,
    PRP_DIALOG,
    PRP_DIALOGDEFAULT,
    PRP_DIALOGEND,
    PRP_PAGES,
    PRP_TEST,
    PRP_PING,
    PRP_PONG,
    PRP_ERROR,
    PRP_SHUTDOWN
} PrpKind;

typedef struct {
    int format, width, height, length;
} PrpImage;

enum { PRP_AREA_NORMAL, PRP_AREA_LINK, PRP_AREA_TEXT };

typedef struct {
    int x, y, width, height, kind;
} PrpArea;

typedef enum { PRP_ALERT, PRP_CONFIRM, PRP_PROMPT } PrpDialogType;

/* Strings borrow the mutable input line. page and focus use -1 for absent. */
typedef struct {
    PrpKind kind;
    int page, dialog_id;
    PrpDialogType dialog_type;
    const char *origin;
    const char *text;
    int scroll, formats, back, forward, loading, focus, count, width, height;
    int scroll_x, scroll_y; /* Both -1 when SIZE omits the pair. */
    unsigned features;
    int index, patch, patch_x, patch_y;
    int area_id;
    const char *area_type, *href, *scheme;
    PrpImage image;
    PrpArea area;
    const char *grant, *filename;
    uint64_t file_size;
} PrpMessage;

typedef struct {
    int width, height, percent;
} PrpView;

typedef struct {
    PrpView view;
    int formats, preferred, colors, quality;
    char dither;
    unsigned features;
    int updates;
    PrpPopup popup;
} PrpOffer;

typedef enum {
    PRP_NAV,
    PRP_BACK,
    PRP_FORWARD,
    PRP_RELOAD,
    PRP_REFRESH,
    PRP_VIEW,
    PRP_SCROLL,
    PRP_WHEEL,
    PRP_CLICK,
    PRP_TYPE,
    PRP_BACKSPACE,
    PRP_ENTER,
    PRP_SAMPLE,
    PRP_NEWPAGE,
    PRP_LIST,
    PRP_CLOSE,
    PRP_SEARCH,
    PRP_NEXT,
    PRP_PREV,
    PRP_CLEAR,
    PRP_GETSELECTION,
    PRP_CLEARSELECTION,
    PRP_SELECTALL,
    PRP_SELECTALL_DOCUMENT,
    PRP_AUTH,
    PRP_MOUSE,
    PRP_DOWN,
    PRP_UP,
    PRP_KEY,
    PRP_STOP
} PrpAction;

typedef struct {
    PrpAction action;
    const char *text;
    int x, y, format;
    int dx, dy; /* Signed wheel deltas at viewport point (x, y). */
    int button, count;
    unsigned modifiers;
    /* TEST uses only width and height. Zero for both requests 640 by 480. */
    PrpView view;
    int full;
} PrpRequest;

/* 0 on success. Parsing needs a writable byte at line[length]. */
int prp_parse(char *line, size_t length, unsigned features, PrpMessage *message);
int prp_utf8_valid(const void *bytes, size_t length);
int prp_text_valid(const char *text, size_t n);
int prp_features(unsigned features, char out[PRP_LINE_N]);
int prp_hello(PrpView view, const char *token, char out[PRP_LINE_N]);
const char *prp_popup_name(PrpPopup policy);
int prp_endpoint(const char *server, int tls, char out[PRP_ENDPOINT_N]);
int prp_encode_dialog(int page, int id, int ok, const char *value,
                      char out[PRP_LINE_N]);
int prp_encode(const PrpRequest *request, int page, char out[PRP_LINE_N]);
void prp_scale(char out[PRP_SCALE_N], int percent);
int prp_view_valid(PrpView view);
const char *prp_format_name(int format);
int prp_image_matches(const PrpImage *image, const unsigned char *data, size_t length);

#endif
