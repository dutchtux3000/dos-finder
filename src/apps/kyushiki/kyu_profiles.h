#ifndef KYU_PROFILES_H
#define KYU_PROFILES_H

#include "apps/kyushiki/prp_proto.h"
#include "apps/kyushiki/wrp_proto.h"

enum { PRP_INACTIVE_ALL = -1 };
enum { PRP_ZOOM_COUNT = 15, PRP_DELAY_COUNT = 5, PRP_DELAY_DEFAULT = 2 };
extern const int prp_delays_ms[PRP_DELAY_COUNT];
extern const int prp_zooms[PRP_ZOOM_COUNT];

typedef struct {
    char host[KYU_HOST_N];
    char type[8], colors[8], dither[2];
    int zoom, quality, tls, level, updates;
    PrpPopup popup;
    int mouse_rate, delay_index, inactive_tabs;
} PrpSettings;

/* The single download field in WrpSettings serves both protocols. */
int kyu_profiles_load(WrpSettings *wrp, PrpSettings *prp, int *selected, int colors);
int kyu_profiles_save(const WrpSettings *wrp, const PrpSettings *prp, int selected);

#endif
