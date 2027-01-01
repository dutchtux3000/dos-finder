#ifndef KYU_DEBUG_H
#define KYU_DEBUG_H
#include "apps/kyushiki/prp_proto.h"
#include "ui/finderui.h"

enum { KYU_IN, KYU_OUT, KYU_IMAGE, KYU_LOCAL };
UiWindow *kyu_debug_window(void);
void kyu_debug_open(void);
void kyu_debug_disconnect(void);
void kyu_debug_dispose(UiWindow *w);
void kyu_debug(int prp, int direction, const char *text);
void kyu_debug_sent(const char *line, size_t n);
void kyu_debug_received(const char *line, size_t n);
void kyu_debug_request(int prp, const char *url, const char *post);
void kyu_debug_image(int prp, const char *format, int width, int height, long n,
                     int failed);
#endif
