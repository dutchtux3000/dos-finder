#include <string.h>

#include "apps/settings/settings_internal.h"
#include "res/resources.h"
#include "platform/ftp_net.h"

#define SET_REFRESH_W 80
#define SET_NETWORK_GROUP_Y 16
#define SET_NETWORK_GROUP_PAD 28
#define SET_NETWORK_FIXED_ROWS 4
#define SET_NETWORK_ROW_H 14

static NetworkInfo g_network_info;
static const char *g_network_status;
static int g_network_held;

static int
network_group_height(void)
{
    int dns_rows;

    if (g_network_status) return SET_NETWORK_GROUP_PAD + ICON_SIZE;
    dns_rows = g_network_info.dns_count ? g_network_info.dns_count : 1;
    return SET_NETWORK_GROUP_PAD
           + (SET_NETWORK_FIXED_ROWS + dns_rows) * SET_NETWORK_ROW_H;
}

void
settings_draw_network(const SetLay *L, int focus)
{
    static const char *labels[] = {"MAC address", "IP address", "Subnet mask",
                                   "Gateway", "DNS servers"};
    const char *values[] = {g_network_info.mac, g_network_info.address,
                            g_network_info.mask, g_network_info.gateway,
                            g_network_info.dns[0]};
    int x, y, i;
    UiColor fg, bg;

    x = L->gx + SET_IN;
    y = L->network_y + 20;
    fg = ui_color_black();
    bg = ui_color_white();
    ui_draw_group(L->gx, L->network_y, L->gw, L->network_h, "Network");
    ui_icon_blit(x, y, icon_settings(PAGE_NETWORK), 0);
    ui_draw_button(x, L->refresh_y, SET_REFRESH_W, UI_BTN_H, "Refresh",
                   settings_hit == HIT_REFRESH && settings_over, focus == HIT_REFRESH);
    x += ICON_SIZE + SET_IN;
    if (g_network_status) {
        ui_text_face(UI_FONT_PC6X8, x, y, g_network_status, fg, bg);
        return;
    }
    for (i = 0; i < (int)(sizeof(labels) / sizeof(labels[0])); i++) {
        ui_text_face(UI_FONT_PC8X8, x, y, labels[i], fg, bg);
        ui_text_face(UI_FONT_PC6X8, x + 104, y, values[i][0] ? values[i] : "Not set",
                     fg, bg);
        y += SET_NETWORK_ROW_H;
    }
    for (i = 1; i < g_network_info.dns_count; i++, y += SET_NETWORK_ROW_H) {
        ui_text_face(UI_FONT_PC6X8, x + 104, y, g_network_info.dns[i], fg, bg);
    }
}

void
settings_network_refresh(UiWindow *w)
{
    ui_cursor_begin_wait();
    g_network_status = network_info_read(&g_network_info, &g_network_held);
    ui_cursor_end_wait();
    settings_invalidate(w);
}

static void
layout_network(SetLay *L)
{
    L->network_y = L->py + SET_NETWORK_GROUP_Y;
    L->network_h = network_group_height();
    L->refresh_y = L->network_y + L->network_h + SET_IN;
}

static int
hit_network(const SetLay *L, int mx, int my, int *idx)
{
    (void)idx;
    if (ui_in_rect(mx, my, L->gx + SET_IN, L->refresh_y, SET_REFRESH_W, UI_BTN_H)) {
        return HIT_REFRESH;
    }
    return HIT_NONE;
}

static void
activate_network(UiWindow *w, int focus)
{
    if (focus == HIT_REFRESH) {
        settings_network_refresh(w);
        return;
    }
}

static int
focus_network(const SetLay *L, int focus, int *y, int *h)
{
    (void)h;
    switch (focus) {
    case HIT_REFRESH:
        *y = L->refresh_y;
        break;
    default:
        return 0;
    }
    return 1;
}

void
settings_network_reset(void)
{
    g_network_status = NULL;
    memset(&g_network_info, 0, sizeof(g_network_info));
}

void
settings_network_release(void)
{
    if (g_network_held) {
        ftp_network_release();
        g_network_held = 0;
    }
}

static const int k_network[] = {HIT_PAGES, HIT_REFRESH, HIT_OK, HIT_CANCEL, HIT_APPLY};

const SettingsPage settings_network = {
    .height = SET_NETWORK_GROUP_Y + SET_NETWORK_GROUP_PAD + 2 * SET_IN + UI_BTN_H
              + (SET_NETWORK_FIXED_ROWS + NETWORK_DNS_MAX) * SET_NETWORK_ROW_H,
    .layout = layout_network,
    .hit = hit_network,
    .focus_chain = k_network,
    .focus_count = sizeof(k_network) / sizeof(k_network[0]),
    .focus_bounds = focus_network,
    .activate = activate_network,
};
