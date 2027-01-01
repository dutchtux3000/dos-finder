#include <stdio.h>
#include <string.h>

#include "apps/kyushiki/kyu_profiles.h"
#include "apps/kyushiki/prp_proto.h"
#include "host/app_storage.h"
#include "shell/types.h"

#define KYU_ID "KYUSHIKI.APP"

const int prp_delays_ms[PRP_DELAY_COUNT] = {100, 250, 500, 750, 1000};
const int prp_zooms[PRP_ZOOM_COUNT] = {50,  60,  70,  80,  90,  100, 110, 120,
                                       130, 150, 175, 200, 250, 300, 400};

static const char *const keys[] = {"wrp_host", "wrp_type",    "wrp_colors",
                                   "wrp_zoom", "wrp_quality", "wrp_refresh",
                                   NULL};

static int
stage(AppStorage *store, const WrpSettings *wrp, const PrpSettings *prp, int selected)
{
    char buf[KYU_HOST_N], zoom[PRP_SCALE_N], quality[16], updates[12], mouse[12],
        inactive[12];
    int i;

    for (i = 0; keys[i]; i++) {
        if (wrp_setting_format(wrp, keys[i] + 4, buf, sizeof(buf))
            || app_storage_set(store, KYU_ID, keys[i], buf)
            || app_storage_set(store, KYU_ID, keys[i] + 4, NULL)) {
            return -1;
        }
    }
    if ((prp->level != 1 && prp->level != 2) || !prp_popup_name(prp->popup)
        || prp->updates < 0 || prp->updates > 30 || (unsigned)prp->mouse_rate > 30
        || prp->inactive_tabs < PRP_INACTIVE_ALL || prp->inactive_tabs >= PRP_PAGE_LIMIT
        || (unsigned)prp->delay_index >= PRP_DELAY_COUNT) {
        return -1;
    }
    snprintf(buf, sizeof(buf), "%d", prp_delays_ms[prp->delay_index]);
    snprintf(updates, sizeof(updates), "%d", prp->updates);
    snprintf(mouse, sizeof(mouse), "%d", prp->mouse_rate);
    snprintf(inactive, sizeof(inactive), "%d", prp->inactive_tabs);
    prp_scale(zoom, prp->zoom);
    snprintf(quality, sizeof(quality), "%d", prp->quality);
    if (app_storage_set(store, KYU_ID, "protocol", selected ? "prp" : "wrp")
        || app_storage_set(store, KYU_ID, "download", wrp->download)
        || app_storage_set(store, KYU_ID, "prp_host", prp->host)
        || app_storage_set(store, KYU_ID, "prp_type", prp->type)
        || app_storage_set(store, KYU_ID, "prp_colors", prp->colors)
        || app_storage_set(store, KYU_ID, "prp_dither", prp->dither)
        || app_storage_set(store, KYU_ID, "prp_zoom", zoom)
        || app_storage_set(store, KYU_ID, "prp_quality", quality)
        || app_storage_set(store, KYU_ID, "prp_level", prp->level == 2 ? "2" : "1")
        || app_storage_set(store, KYU_ID, "prp_updates", prp->updates ? updates : "off")
        || app_storage_set(store, KYU_ID, "prp_debounce", buf)
        || app_storage_set(store, KYU_ID, "prp_inactive_tabs",
                           prp->inactive_tabs == PRP_INACTIVE_ALL ? "all" : inactive)
        || app_storage_set(store, KYU_ID, "prp_mouse", prp->mouse_rate ? mouse : "off")
        || app_storage_set(store, KYU_ID, "prp_newpage", prp_popup_name(prp->popup))
        || app_storage_set(store, KYU_ID, "prp_tls", prp->tls ? "1" : "0")) {
        return -1;
    }
    return app_storage_commit(store, KYU_ID);
}

int
kyu_profiles_save(const WrpSettings *wrp, const PrpSettings *prp, int selected)
{
    AppStorage store = {0};
    int result;

    result = stage(&store, wrp, prp, selected);
    app_storage_dispose(&store);
    return result;
}

static void
load_rate(AppStorage *store, const char *key, int *out)
{
    char buf[12];
    int rate;

    if (app_storage_get(store, KYU_ID, key, buf, sizeof(buf)) != 1) return;
    if (!strcmp(buf, "off")) {
        *out = 0;
    } else if (buf[0] >= '1' && buf[0] <= '9' && strlen(buf) <= 2
               && strspn(buf, "0123456789") == strlen(buf)) {
        rate = buf[0] - '0';
        if (buf[1]) {
            rate = rate * 10 + buf[1] - '0';
        }
        if (rate <= 30) {
            *out = rate;
        }
    }
}

static int
load(AppStorage *store, WrpSettings *wrp, PrpSettings *prp, int *selected)
{
    char buf[KYU_HOST_N], old[KYU_HOST_N];
    int i, found, legacy, migrate = FINDER_FALSE;
    WrpSettings numeric = {0};

    for (i = 0; keys[i]; i++) {
        found = app_storage_get(store, KYU_ID, keys[i], buf, sizeof(buf));
        legacy = app_storage_get(store, KYU_ID, keys[i] + 4, old, sizeof(old));
        if (found < 0 || legacy < 0) return -1;
        if (legacy) {
            migrate = FINDER_TRUE;
        }
        if (found || legacy) {
            wrp_settings_apply_line(wrp, keys[i] + 4, found ? buf : old);
        }
    }
    /* The complete file is cached after the first successful read. */
    if (app_storage_get(store, KYU_ID, "protocol", buf, sizeof(buf)) == 1) {
        *selected = !strcmp(buf, "prp");
    }
    app_storage_get(store, KYU_ID, "download", wrp->download, sizeof(wrp->download));
    app_storage_get(store, KYU_ID, "prp_host", prp->host, sizeof(prp->host));
    if (app_storage_get(store, KYU_ID, "prp_level", buf, sizeof(buf)) == 1
        && !strcmp(buf, "2")) {
        prp->level = 2;
    }
    if (app_storage_get(store, KYU_ID, "prp_newpage", buf, sizeof(buf)) == 1) {
        for (i = PRP_ALLOW; i <= PRP_SAMEPAGE; i++) {
            if (!strcmp(buf, prp_popup_name(i))) {
                prp->popup = i;
                break;
            }
        }
    }
    load_rate(store, "prp_updates", &prp->updates);
    load_rate(store, "prp_mouse", &prp->mouse_rate);
    if (app_storage_get(store, KYU_ID, "prp_inactive_tabs", buf, sizeof(buf)) == 1) {
        char count[12];

        for (i = 0; i < PRP_PAGE_LIMIT; i++) {
            snprintf(count, sizeof(count), "%d", i);
            if (!strcmp(buf, count)) {
                prp->inactive_tabs = i;
                break;
            }
        }
    }
    if (app_storage_get(store, KYU_ID, "prp_debounce", buf, sizeof(buf)) == 1) {
        char delay[12];

        for (i = 0; i < PRP_DELAY_COUNT; i++) {
            snprintf(delay, sizeof(delay), "%d", prp_delays_ms[i]);
            if (!strcmp(buf, delay)) {
                prp->delay_index = i;
                break;
            }
        }
    }
    if (app_storage_get(store, KYU_ID, "prp_tls", buf, sizeof(buf)) == 1) {
        prp->tls = !strcmp(buf, "1");
    }
    if (app_storage_get(store, KYU_ID, "prp_type", buf, sizeof(buf)) == 1
        && (!strcmp(buf, "jpeg") || !strcmp(buf, "gif"))) {
        strcpy(prp->type, buf);
    }
    if (app_storage_get(store, KYU_ID, "prp_colors", buf, sizeof(buf)) == 1
        && (!strcmp(buf, "2") || !strcmp(buf, "16") || !strcmp(buf, "216")
            || !strcmp(buf, "256"))) {
        strcpy(prp->colors, buf);
    }
    if (app_storage_get(store, KYU_ID, "prp_dither", buf, sizeof(buf)) == 1
        && (!strcmp(buf, "d") || !strcmp(buf, "p"))) {
        strcpy(prp->dither, buf);
    }
    if (app_storage_get(store, KYU_ID, "prp_zoom", buf, sizeof(buf)) == 1) {
        char scale[PRP_SCALE_N];

        for (i = 0; i < PRP_ZOOM_COUNT; i++) {
            prp_scale(scale, prp_zooms[i]);
            if (!strcmp(buf, scale)) {
                prp->zoom = prp_zooms[i];
                break;
            }
        }
    }
    if (app_storage_get(store, KYU_ID, "prp_quality", buf, sizeof(buf)) == 1
        && !wrp_settings_apply_line(&numeric, "quality", buf)) {
        prp->quality = numeric.quality;
    }
    if (migrate && stage(store, wrp, prp, *selected)) return -2;
    return 0;
}

int
kyu_profiles_load(WrpSettings *wrp, PrpSettings *prp, int *selected, int colors)
{
    AppStorage store = {0};
    int result;

    wrp_settings_defaults(wrp, colors);
    *prp = (PrpSettings){"",
                         "png",
                         "full",
                         "n",
                         100,
                         75,
                         FINDER_FALSE,
                         1,
                         4,
                         PRP_ALLOW,
                         20,
                         PRP_DELAY_DEFAULT,
                         PRP_INACTIVE_ALL};
    *selected = FINDER_FALSE;
    result = load(&store, wrp, prp, selected);
    app_storage_dispose(&store);
    return result;
}
