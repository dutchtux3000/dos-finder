#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apps/kyushiki/kyu_pixels.h"
#include "apps/kyushiki/prp_transport.h"
#include "platform/plat_memory.h"

static const PrpOffer offer = {
    {1, 1, 100}, PRP_PNG | PRP_JPEG | PRP_GIF, PRP_PNG, 16, 75, 'p', PRP_F_SCROLL, 0,
    PRP_ALLOW};
static const unsigned char gif[] = {'G', 'I', 'F', '8', '9', 'a', 1,   0,  1, 0, 128, 0,
                                    0,   0,   0,   0,   255, 255, 255, 44, 0, 0, 0,   0,
                                    1,   0,   1,   0,   0,   2,   2,   68, 1, 0, 59};
static PrpSession session;
static uint32_t now;
static const char selected[] = " \t\r\n\xc3\xa9 ";
static int selection_reads;
static int frames, samples, downloads, reject_frame;

static int
sink(void *ctx, const PrpMessage *m, const unsigned char *body)
{
    assert(ctx == &session);
    if (m->kind == PRP_TEXT) {
        assert(m->page == 0);
        if (m->count) {
            assert(m->count == sizeof(selected) - 1
                   && !memcmp(body, selected, m->count));
        } else {
            assert(!body);
        }
        selection_reads++;
        return 0;
    }
    if (m->kind == PRP_TEST || m->kind == PRP_FRAME) {
        assert(body && m->image.length == sizeof(gif)
               && !memcmp(gif, body, sizeof(gif)));
        if (reject_frame) return -reject_frame;
        if (m->kind == PRP_TEST) {
            samples++;
        } else {
            frames++;
        }
    } else {
        assert(!body);
    }
    if (m->kind == PRP_DOWNLOAD) {
        assert(!strcmp(m->grant, "token") && !strcmp(m->filename, "hello.txt"));
        assert(m->file_size == 0 && !strcmp(m->text, "/file"));
        downloads++;
    }
    return 0;
}

static int
receive(const char *text)
{
    return prp_receive(&session, 0, text, strlen(text), 1, now);
}

static void
line(const char *text)
{
    assert(!receive(text));
}

static void
expect(const char *text)
{
    size_t n;
    const char *ptr = prp_output(&session, &n);

    assert(ptr && n == strlen(text) && !memcmp(ptr, text, n));
    /* A short send must not merge the next command with this one. */
    prp_sent(&session, 1, now);
    ptr = prp_output(&session, &n);
    assert(ptr && n == strlen(text) - 1 && !memcmp(ptr, text + 1, n));
    prp_sent(&session, n, now);
}

static void
open_session(const char *target)
{
    assert(!prp_begin(&session, &offer, target, sink, &session, now));
    assert(!session.queued && session.state == PRP_CONNECTING);
    assert(!prp_opened(&session, now));
    expect("HELLO 1 1 1 1.0\n");
    expect("FEATURES scroll\n");
    expect("FORMATS png jpeg gif\n");
    expect("PREFER format png\n");
    expect("PREFER quality 75\n");
    expect("PREFER colors 16\n");
    expect("PREFER dither p\n");
    expect("READY\n");
    assert(!session.queued);
}

static void
answer(int scroll)
{
    line("SESSION secret");
    line(scroll ? "FEATURES future scroll" : "FEATURES");
    line("FORMATS gif future");
    line("PAGE 0 about:blank");
    assert(session.state == PRP_INITIALIZING && session.formats == PRP_GIF);
}

static void
body(void)
{
    assert(!prp_receive(&session, 1, gif, 5, 0, now));
    assert(!prp_receive(&session, 1, gif + 5, sizeof(gif) - 5, 1, now));
}

static void
sized_snapshot(int focus, const char *size)
{
    line("TITLE 0 A long  title\r\n");
    line("HISTORY 0 1 0");
    if (session.scroll) {
        line(size);
    }
    line("FRAME 0 gif 1 1 35 7 future");
    body();
    assert(!prp_ready(&session));
    line("MAP 0 1");
    line("EXTENSION 0 42");
    line("AREA 0 0 0 0 1 1 input");
    line(focus ? "FOCUS 0 0" : "FOCUS 0 none");
    if (session.features & PRP_F_SELECTION) {
        line("SELECTION 0 0");
    }
    line("STATUS 0 0 http://site/");
}

static void
snapshot(int focus)
{
    sized_snapshot(focus, "SIZE 0 20 40 1");
}

static void
test_lines(void)
{
    static const char *const invalid[] = {"",
                                          "\n",
                                          "FOCUS 1 neon",
                                          "FOCUS 1 -1",
                                          "TITLE 0 bad\nPING",
                                          "PING\r\r",
                                          "HISTORY 1 0",
                                          "SIZE 1 2 3 2",
                                          "SIZE 1 2 3 1 -1 0",
                                          "SIZE 1 2 3 1 0 invalid",
                                          "SIZE 1 2 3 1 0 2147483648",
                                          "MAP 2147483648 1",
                                          "STATUS 1 0",
                                          "FRAME 0 gif 1 1 4194305",
                                          "TEST gif 0 1 1",
                                          "DOWNLOAD 0 t a 18446744073709551616 /x",
                                          "TITLE 0 \xc0\x80",
                                          "TITLE 0 \xed\xa0\x80",
                                          "TITLE 0 \xf4\x90\x80\x80",
                                          "TITLE 0 \xf0\x90"};
    static const char *const bad_hosts[] = {
        "",           ":123",        "user@host:80", "host:0",
        "host:65536", "host:1/path", "ws://host:80", "host:12?key",
        "host:1#f",   "bad host:1",  "host:80\r"};
    char buf[PRP_LINE_N], nul[] = "TITLE 0 a\0b";
    size_t i;
    PrpMessage m;
    PrpRequest r = {.action = PRP_TYPE, .text = "a\nQUIT"};
    PrpImage jpeg = {PRP_JPEG, 1, 2, 12};
    unsigned char sof[] = {255, 216, 255, 192, 0, 8, 8, 0, 2, 0, 1, 1};

    strcpy(buf, "AREA 0 1 -2 3 10 5 text");
    assert(!prp_parse(buf, strlen(buf), 0, &m) && m.area.kind == PRP_AREA_TEXT
           && m.area.x == -2 && m.area.y == 3 && m.area.width == 10
           && m.area.height == 5);
    strcpy(buf, "AREA 0 2 0 0 99999999999 5 a");
    assert(!prp_parse(buf, strlen(buf), 0, &m) && m.area.kind == PRP_AREA_NORMAL);
    assert(prp_parse(nul, sizeof(nul) - 1, 0, &m));
    for (i = 0; i < sizeof(invalid) / sizeof(*invalid); i++) {
        strcpy(buf, invalid[i]);
        assert(prp_parse(buf, strlen(buf), 0, &m));
    }
    for (i = 0; i < sizeof(bad_hosts) / sizeof(*bad_hosts); i++) {
        assert(prp_endpoint(bad_hosts[i], 0, buf));
    }
    assert(!prp_endpoint("home:65535", 1, buf) && !strcmp(buf, "wss://home:65535/prp"));
    strcpy(buf, "TITLE 0  a  b \xf0\x90\x80\x80\r");
    assert(!prp_parse(buf, strlen(buf), 0, &m)
           && !strcmp(m.text, " a  b \xf0\x90\x80\x80"));
    strcpy(buf, "TITLE 0");
    assert(!prp_parse(buf, strlen(buf), 0, &m) && !*m.text);
    strcpy(buf, "DOWNLOAD 1 key a 18446744073709551615 /a");
    assert(!prp_parse(buf, strlen(buf), 0, &m) && m.file_size == UINT64_MAX);
    assert(prp_encode(&r, 0, buf));
    r.text = "  words  ";
    assert(!prp_encode(&r, 3, buf) && !strcmp(buf, "TYPE 3   words  \n"));
    r.action = PRP_VIEW;
    r.view = (PrpView){1920, 1080, 400};
    assert(!prp_encode(&r, 4, buf) && !strcmp(buf, "VIEW 4 1920 1080 4.0\n"));
    r.view.percent = 175;
    assert(!prp_encode(&r, 4, buf) && !strcmp(buf, "VIEW 4 1920 1080 1.75\n"));
    r.view.percent = 50;
    assert(!prp_encode(&r, 4, buf) && !strcmp(buf, "VIEW 4 1920 1080 0.5\n"));
    r.view.percent = 401;
    assert(prp_encode(&r, 4, buf));
    assert(prp_image_matches(&jpeg, sof, sizeof(sof)));
    sof[5] = 20;
    assert(!prp_image_matches(&jpeg, sof, sizeof(sof)));
}

static void
test_level2_lines(void)
{
    static const struct {
        PrpRequest request;
        const char *line;
    } cases[] = {
        {{.action = PRP_NEWPAGE}, "NEWPAGE\n"},
        {{.action = PRP_WHEEL, .x = 620, .y = 90, .dy = -80},
         "SCROLL 12 0 -80 620 90\n"},
        {{.action = PRP_STOP}, "STOP 12\n"},
        {{.action = PRP_LIST}, "LIST\n"},
        {{.action = PRP_CLOSE}, "CLOSE 12\n"},
        {{.action = PRP_SEARCH, .text = "a  b"}, "SEARCH 12 a  b\n"},
        {{.action = PRP_SEARCH, .text = ""}, "SEARCH 12 \n"},
        {{.action = PRP_NEXT}, "NEXT 12\n"},
        {{.action = PRP_PREV}, "PREV 12\n"},
        {{.action = PRP_CLEAR}, "CLEAR 12\n"},
        {{.action = PRP_AUTH}, "AUTH 12 basic\n"},
        {{.action = PRP_AUTH, .text = "user:p a:ss"}, "AUTH 12 basic user:p a:ss\n"},
        {{.action = PRP_CLICK, .button = 1, .count = 3}, "CLICK 12 0 0 1 3\n"},
        {{.action = PRP_CLICK, .button = 2}, "CLICK 12 0 0 2\n"},
        {{.action = PRP_DOWN, .button = 3, .count = 2, .modifiers = PRP_ALT},
         "DOWN 12 0 0 3 2 alt\n"},
        {{.action = PRP_MOUSE,
          .x = 9,
          .modifiers = PRP_SHIFT | PRP_CTRL | PRP_ALT | PRP_META},
         "MOUSE 12 9 0 shift ctrl alt meta\n"},
        {{.action = PRP_UP, .x = 9, .button = 3, .count = 2}, "UP 12 9 0 3 2\n"},
        {{.action = PRP_KEY, .text = "a", .modifiers = PRP_CTRL}, "KEY 12 a ctrl\n"},
        {{.action = PRP_KEY, .text = "pagedown"}, "KEY 12 pagedown\n"},
        {{.action = PRP_KEY, .text = "meta"}, "KEY 12 meta\n"},
    };
    static const PrpRequest bad[] = {
        {.action = PRP_WHEEL, .x = -1},
        {.action = PRP_WHEEL, .y = -1},
        {.action = PRP_WHEEL, .button = 1},
        {.action = PRP_WHEEL, .modifiers = PRP_CTRL},
        {.action = PRP_KEY, .text = "meta", .modifiers = PRP_META},
        {.action = PRP_KEY, .text = "unknown"},
        {.action = PRP_TYPE, .text = "a", .modifiers = PRP_CTRL},
        {.action = PRP_AUTH, .text = "user:pass\nQUIT"},
        {.action = PRP_SEARCH, .text = "bad\rquery"},
        {.action = PRP_CLICK, .count = 2},
        {.action = PRP_CLICK, .button = 4},
        {.action = PRP_DOWN},
        {.action = PRP_UP, .button = 1, .count = 4},
        {.action = PRP_MOUSE, .modifiers = 16},
    };
    static const char *const invalid[] = {"PAGES -1",
                                          "TEXT 0 -1",
                                          "TEXT 0 1 extra",
                                          "SELECTION 0",
                                          "SELECTION 0 2147483648",
                                          "PAGES 2147483648",
                                          "MATCH 0 0 1",
                                          "MATCH 1 4 3",
                                          "CHANGED -1",
                                          "NOMATCH",
                                          "AUTHREQ 0",
                                          "UPLOAD 0 grant",
                                          "FRAME 0 png 1 1 5 0",
                                          "FRAME 0 png 1 1 5 -1 0",
                                          "FRAME 0 png 1 1 5 2147483647 0"};
    char buf[PRP_LINE_N];
    PrpMessage m;
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        assert(!prp_encode(&cases[i].request, 12, buf));
        assert(!strcmp(buf, cases[i].line));
    }
    for (i = 0; i < sizeof(bad) / sizeof(*bad); i++) {
        assert(prp_encode(&bad[i], 12, buf));
    }
    for (i = 0; i < sizeof(invalid) / sizeof(*invalid); i++) {
        strcpy(buf, invalid[i]);
        assert(prp_parse(buf, strlen(buf), PRP_F_ALL, &m));
    }
    strcpy(buf, "PAGES 5");
    assert(!prp_parse(buf, strlen(buf), PRP_F_ALL, &m) && m.kind == PRP_PAGES
           && m.count == 5 && m.page == -1);
    strcpy(buf, "MATCH 12 2 3");
    assert(!prp_parse(buf, strlen(buf), PRP_F_ALL, &m) && m.kind == PRP_MATCH
           && m.page == 12 && m.index == 2 && m.count == 3);
    strcpy(buf, "NOMATCH 12");
    assert(!prp_parse(buf, strlen(buf), PRP_F_ALL, &m) && m.kind == PRP_NOMATCH);
    strcpy(buf, "CHANGED 12");
    assert(!prp_parse(buf, strlen(buf), PRP_F_ALL, &m) && m.kind == PRP_CHANGED);
    strcpy(buf, "AUTHREQ 12 basic a  realm");
    assert(!prp_parse(buf, strlen(buf), PRP_F_ALL, &m) && !strcmp(m.scheme, "basic")
           && !strcmp(m.text, "a  realm"));
    strcpy(buf, "UPLOAD 12 token /file");
    assert(!prp_parse(buf, strlen(buf), PRP_F_ALL, &m) && !strcmp(m.grant, "token")
           && !strcmp(m.text, "/file"));
    strcpy(buf, "FRAME 12 png 230 152 1218 90 88");
    assert(!prp_parse(buf, strlen(buf), PRP_F_ALL, &m) && m.patch && m.patch_x == 90
           && m.patch_y == 88);
    strcpy(buf, "FRAME 12 png 1 1 10 0 0");
    assert(!prp_parse(buf, strlen(buf), PRP_F_PARTIAL, &m) && m.patch);
    strcpy(buf, "AREA 12 0 1 2 3 4 a /page");
    assert(!prp_parse(buf, strlen(buf), PRP_F_ALL, &m) && !m.area_id
           && !strcmp(m.area_type, "a") && !strcmp(m.href, "/page"));
}

static void
test_level2_offer(void)
{
    PrpOffer o = offer;
    char buf[PRP_LINE_N];

    assert(!prp_hello(o.view, "1234", buf) && !strcmp(buf, "HELLO 1 1 1 1.0 1234\n"));
    assert(prp_hello(o.view, "id bad", buf) && prp_hello(o.view, "id\nQUIT", buf));
    o.features = PRP_F_ALL;
    o.updates = 4;
    assert(!prp_begin(&session, &o, NULL, sink, &session, now));
    assert(!prp_opened(&session, now));
    expect("HELLO 1 1 1 1.0\n");
    expect(
        "FEATURES scroll multipage partial resume search updates newpage auth upload selection\n");
    expect("FORMATS png jpeg gif\n");
    expect("PREFER format png\n");
    expect("PREFER quality 75\n");
    expect("PREFER colors 16\n");
    expect("PREFER dither p\n");
    expect("PREFER updates 4\n");
    expect("PREFER newpage allow\n");
    expect("READY\n");
    line("SESSION token");
    line("FEATURES search future upload search");
    line("FORMATS png");
    assert(!session.scroll && session.features == (PRP_F_SEARCH | PRP_F_UPLOAD)
           && session.offer.features == PRP_F_ALL);
    prp_dispose(&session);
    o.updates = 31;
    assert(prp_begin(&session, &o, NULL, sink, &session, now));
    o.updates = 0;
    o.features = PRP_F_UPDATES | PRP_F_NEWPAGE;
    o.popup = PRP_SAMEPAGE;
    o.colors = 0;
    assert(!prp_begin(&session, &o, NULL, sink, &session, now));
    assert(!prp_opened(&session, now));
    expect("HELLO 1 1 1 1.0\n");
    expect("FEATURES updates newpage\n");
    expect("FORMATS png jpeg gif\n");
    expect("PREFER format png\n");
    expect("PREFER quality 75\n");
    expect("PREFER updates off\n");
    expect("PREFER newpage samepage\n");
    expect("READY\n");
    line("SESSION token");
    line("FEATURES scroll newpage auth");
    assert(session.features == PRP_F_NEWPAGE && !session.scroll);
    prp_dispose(&session);
}

static void
test_pixel_storage(void)
{
    unsigned char data[257] = {0};
    KyuPixels pixels = {data, 4};
    unsigned int full[2] = {0};
    unsigned i;

    /* Three rows of five pixels, with alternating nibble alignment. */
    assert(kyu_pixel_bytes(15, 4) == 8);
    data[8] = 0xff;
    for (i = 0; i < 15; i++) {
        kyu_pixel_set(&pixels, i, i);
    }
    kyu_pixel_set(&pixels, 5, 15);
    kyu_pixel_set(&pixels, 10, 0);
    for (i = 0; i < 15; i++) {
        assert(kyu_pixel_get(&pixels, i) == (i == 5 ? 15 : i == 10 ? 0 : i));
    }
    assert(data[8] == 0xff);
    pixels.bits = 8;
    assert(kyu_pixel_bytes(256, 8) == 256);
    for (i = 0; i < 256; i++) {
        kyu_pixel_set(&pixels, i, 255 - i);
    }
    for (i = 0; i < 256; i++) {
        assert(kyu_pixel_get(&pixels, i) == 255 - i);
    }
    assert(!data[256]);
    /* Odd rows and unaligned starts must preserve all mapped color bits. */
    for (pixels.bits = 16; pixels.bits <= 24; pixels.bits += 8) {
        unsigned mask = (1u << pixels.bits) - 1;
        size_t bytes = 15 * (pixels.bits / 8);

        assert(kyu_pixel_bytes(15, pixels.bits) == bytes);
        pixels.data = data + 1;
        data[0] = data[bytes + 1] = 0xa5;
        for (i = 0; i < 15; i++) {
            kyu_pixel_set(&pixels, i, (0x123456u * i) & mask);
        }
        kyu_pixel_set(&pixels, 5, mask);
        for (i = 0; i < 15; i++) {
            assert(kyu_pixel_get(&pixels, i)
                   == (i == 5 ? mask : (0x123456u * i) & mask));
        }
        assert(data[0] == 0xa5 && data[bytes + 1] == 0xa5);
    }
    pixels = (KyuPixels){(unsigned char *)full, 32};
    assert(kyu_pixel_bytes(2, 32) == sizeof(full));
    kyu_pixel_set(&pixels, 1, 0xabcdef);
    assert(!full[0] && kyu_pixel_get(&pixels, 1) == 0xabcdef);
}

static void
test_sample_size(void)
{
    PrpRequest r = {.action = PRP_SAMPLE, .format = PRP_GIF};
    char buf[PRP_LINE_N];

    assert(!prp_encode(&r, -1, buf) && !strcmp(buf, "TEST gif\n"));
    r.view.width = 1920;
    assert(prp_encode(&r, -1, buf));
    r.view.height = 1080;
    assert(!prp_encode(&r, -1, buf) && !strcmp(buf, "TEST gif 1920 1080\n"));
    r.view.width++;
    assert(prp_encode(&r, -1, buf));
    r.view.width = 0;
    assert(prp_encode(&r, -1, buf));
    r.view.width = 634;
    r.view.height++;
    assert(prp_encode(&r, -1, buf));
    r.view.height = 399;
    open_session(NULL);
    answer(1);
    snapshot(1);
    assert(!prp_request(&session,
                        &(PrpRequest){.action = PRP_SAMPLE, .format = PRP_GIF}, now));
    expect("TEST gif\n");
    assert(session.sample.width == 640 && session.sample.height == 480);
    line("ERROR viewport is out of range");
    assert(prp_ready(&session) && !session.page.failed);
    assert(!prp_request(&session, &r, now));
    expect("TEST gif 634 399\n");
    assert(receive("TEST gif 1 1 35") < 0);
    prp_dispose(&session);
}

static void
test_navigation(void)
{
    PrpRequest r = {.action = PRP_TYPE, .text = "hi"};
    PrpPage old;

    open_session("two words");
    answer(1);
    line("FUTURE 4");
    assert(prp_request(&session, &r, now));
    assert(!session.queued);
    snapshot(0);
    expect("NAV 0 two words\n");
    assert(!prp_ready(&session));
    line("STATUS 0 1 http://site/");
    line("DOWNLOAD 0 token hello.txt 0 /file");
    line("PING\n");
    expect("PONG\n");
    snapshot(0);
    assert(prp_ready(&session) && downloads == 1 && frames == 2);
    assert(prp_request(&session, &(PrpRequest){.action = PRP_NEWPAGE}, now));
    assert(prp_request(&session, &(PrpRequest){.action = PRP_CLICK, .button = 2}, now));
    assert(!session.queued && prp_ready(&session));
    assert(!strcmp(session.page.title, "A long  title"));
    assert(prp_request(&session, &r, now));
    r.action = PRP_FORWARD;
    assert(prp_request(&session, &r, now));
    r.action = PRP_CLICK;
    r.x = 1;
    assert(prp_request(&session, &r, now));
    r.x = 0;
    assert(!prp_request(&session, &r, now));
    expect("CLICK 0 0 0\n");
    snapshot(1);
    r.action = PRP_TYPE;
    assert(!prp_request(&session, &r, now));
    expect("TYPE 0 hi\n");
    snapshot(1);
    r.action = PRP_BACKSPACE;
    assert(!prp_request(&session, &r, now));
    expect("KEY 0 backspace\n");
    snapshot(1);
    r.action = PRP_ENTER;
    assert(!prp_request(&session, &r, now));
    expect("KEY 0 enter\n");
    snapshot(0);
    r.action = PRP_SCROLL;
    r.x = 19;
    r.y = 40;
    assert(prp_request(&session, &r, now));
    r.y = 39;
    assert(!prp_request(&session, &r, now));
    expect("SCROLL 0 19 39 -1 -1\n");
    snapshot(0);
    assert(session.page.x == 19 && session.page.y == 39);
    {
        PrpRequest wheel = {.action = PRP_WHEEL, .dx = -80, .dy = 80};
        int i;

        wheel.x = 1;
        assert(prp_request(&session, &wheel, now));
        wheel.x = 0;
        wheel.y = 1;
        assert(prp_request(&session, &wheel, now));
        wheel.y = 0;
        assert(!prp_request(&session, &wheel, now));
        expect("SCROLL 0 -80 80 0 0\n");
        snapshot(0);
        assert(session.page.x == 19 && session.page.y == 39);
        sized_snapshot(0, "SIZE 0 1 1 0");
        for (i = 0; i < 2; i++) {
            assert(!prp_request(&session, &wheel, now));
            expect("SCROLL 0 -80 80 0 0\n");
            assert(!prp_ready(&session));
            sized_snapshot(0, "SIZE 0 1 1 0");
            assert(!session.page.x && !session.page.y && !session.queued);
        }
    }
    sized_snapshot(0, "SIZE 0 20 40 1 4 12 future");
    assert(session.page.x == 4 && session.page.y == 12 && !session.queued);
    sized_snapshot(0, "SIZE 0 20 40 1 ignored");
    assert(session.page.x == 4 && session.page.y == 12 && !session.queued);
    sized_snapshot(0, "SIZE 0 3 6 1");
    assert(session.page.x == 2 && session.page.y == 5 && !session.queued);
    sized_snapshot(0, "SIZE 0 20 40 1 0 0");
    assert(!session.page.x && !session.page.y && !session.queued);
    old = session.page;
    r.action = PRP_SAMPLE;
    r.view = (PrpView){1, 1, 0};
    r.format = PRP_PNG;
    assert(prp_request(&session, &r, now));
    r.format = PRP_GIF;
    assert(!prp_request(&session, &r, now));
    expect("TEST gif 1 1\n");
    line("TEST gif 1 1 35");
    body();
    assert(samples == 1 && !memcmp(&old, &session.page, sizeof(old)));
    r.action = PRP_RELOAD;
    assert(!prp_request(&session, &r, now));
    expect("RELOAD 0\n");
    assert(session.page.navigating);
    line("ERROR 0 navigation failed");
    assert(!session.page.navigating);
    line("STATUS 0 0 http://site/");
    assert(prp_ready(&session) && !strcmp(session.error, "navigation failed"));
    r.action = PRP_REFRESH;
    assert(!prp_request(&session, &r, now));
    expect("REFRESH 0\n");
    snapshot(0);
    assert(!session.error[0]);
    r.action = PRP_VIEW;
    r.view = (PrpView){320, 240, 100};
    assert(!prp_request(&session, &r, now));
    line("PING");
    line("PAGE 99 about:blank");
    expect("PONG\n");
    assert(!session.queued && session.page.view.width == 1);
    assert(!prp_ready(&session) && session.page.focus == -1 && !session.page.back);
    assert(receive("TITLE 0 stale") && session.state == PRP_LOST);
}

static void
test_stop(void)
{
    PrpRequest stop = {.action = PRP_STOP};
    PrpRequest nav = {.action = PRP_NAV, .text = "/slow"};
    PrpSession *s = &session;

    open_session(NULL);
    assert(prp_request(s, &stop, now) && !s->queued);
    answer(0);
    snapshot(1);
    assert(!s->features && !prp_request(s, &stop, now));
    expect("STOP 0\n");
    assert(prp_ready(s));
    assert(!prp_request(s, &nav, now));
    expect("NAV 0 /slow\n");
    assert(!prp_request(s, &stop, now));
    expect("STOP 0\n");
    prp_tick(s, now + 31000);
    assert(prp_ready(s) && s->page.focus == 0);
    assert(!prp_request(s, &(PrpRequest){.action = PRP_BACK}, now));
    expect("BACK 0\n");
    line("STATUS 0 1 /slow");
    assert(!prp_request(s, &stop, now));
    expect("STOP 0\n");
    assert(!prp_ready(s) && s->page.loading);
    line("PING");
    expect("PONG\n");
    snapshot(0);
    assert(prp_ready(s) && !*s->error && !strcmp(s->page.url, "http://site/"));
    assert(!prp_request(s, &(PrpRequest){.action = PRP_CLICK}, now));
    expect("CLICK 0 0 0\n");
    line("STATUS 0 1 /link");
    assert(!prp_request(s, &stop, now));
    expect("STOP 0\n");
    snapshot(1);
    assert(prp_ready(s) && !s->queued);
    prp_dispose(s);
}

static void
test_live_preferences(void)
{
    PrpOffer image = offer;
    PrpPage before;

    open_session(NULL);
    answer(1);
    image.preferred = PRP_GIF;
    assert(prp_prefer(&session, &image, now) && !session.queued);
    snapshot(1);
    before = session.page;
    image.quality = 101;
    assert(prp_prefer(&session, &image, now) && !session.queued);
    image.quality = 88;
    image.colors = 216;
    image.dither = 'd';
    assert(!prp_prefer(&session, &image, now));
    assert(prp_prefer(&session, &image, now));
    expect("PREFER format gif\n");
    expect("PREFER colors 216\n");
    expect("PREFER dither d\n");
    expect("PREFER quality 88\n");
    expect("REFRESH 0\n");
    snapshot(1);
    assert(prp_ready(&session) && !memcmp(&before, &session.page, sizeof(before)));
    image.preferred = PRP_JPEG;
    assert(prp_prefer(&session, &image, now) && !session.queued);
    image.preferred = PRP_GIF;
    image.colors = 0;
    assert(!prp_prefer(&session, &image, now));
    expect("PREFER colors full\n");
    expect("REFRESH 0\n");
    snapshot(1);
    assert(!prp_prefer(&session, &image, now) && !session.queued);
    prp_dispose(&session);
}

static void
test_failures(void)
{
    unsigned char bad[sizeof(gif)];
    int i;

    open_session(NULL);
    assert(receive("ERROR no common image format"));
    assert(!strcmp(session.error, "no common image format"));
    open_session(NULL);
    line("SESSION id");
    line("FEATURES");
    assert(receive("FORMATS ab8"));
    for (i = 0; i < 11; i++) {
        open_session(NULL);
        answer(1);
        switch (i) {
        case 0:
            assert(prp_receive(&session, 1, gif, sizeof(gif), 1, now));
            break;
        case 1:
            line("MAP 0 1");
            assert(receive("STATUS 0 0 wrong"));
            break;
        case 2:
            assert(receive("FRAME 0 png 1 1 35"));
            break;
        case 3:
            assert(receive("FRAME 0 gif 2 1 35"));
            break;
        case 4:
            assert(prp_receive(&session, 0, "X", PRP_TEXT_MAX + 1, 1, now));
            break;
        default:
            line("FRAME 0 gif 1 1 35");
            if (i == 5) {
                assert(receive("PING"));
            } else if (i == 6) {
                assert(prp_receive(&session, 1, gif, 34, 1, now));
            } else if (i == 7) {
                assert(prp_receive(&session, 1, gif, 36, 1, now));
            } else if (i == 8) {
                assert(!prp_receive(&session, 1, gif, 1, 0, now));
                prp_closed(&session);
            } else {
                memcpy(bad, gif, sizeof(bad));
                if (i == 9) {
                    bad[6] = 2;
                } else {
                    reject_frame = 1;
                }
                assert(prp_receive(&session, 1, bad, sizeof(bad), 1, now));
                reject_frame = 0;
            }
        }
        assert(session.state == PRP_LOST && !session.input && !session.queued);
    }
}

static void
page_line(const char *format, int id)
{
    char buf[128];

    snprintf(buf, sizeof(buf), format, id);
    line(buf);
}

static void
page_snapshot(int id)
{
    page_line("TITLE %d Other", id);
    page_line("HISTORY %d 0 1", id);
    page_line("SIZE %d 10 5 1 4 2", id);
    page_line("FRAME %d gif 1 1 35", id);
    body();
    page_line("MAP %d 0", id);
    page_line("FOCUS %d none", id);
    if (session.features & PRP_F_SELECTION) {
        page_line("SELECTION %d 5", id);
    }
    page_line("STATUS %d 0 /other", id);
}

static void
open_pages(const char *features, PrpPopup policy)
{
    PrpOffer o = offer;
    size_t n;

    o.features |= PRP_F_MULTIPAGE | PRP_F_NEWPAGE;
    o.popup = policy;
    assert(!prp_begin(&session, &o, NULL, sink, &session, now));
    assert(!prp_opened(&session, now));
    expect("HELLO 1 1 1 1.0\n");
    expect("FEATURES scroll multipage newpage\n");
    while (prp_output(&session, &n)) {
        prp_sent(&session, n, now);
    }
    line("SESSION fixture");
    line(features);
    line("FORMATS gif");
    line("PAGE 0 about:blank");
    snapshot(1);
    assert(prp_ready(&session) && session.page_count == 1);
}

static void
test_pages(void)
{
    static const char *const features[] = {
        "FEATURES scroll", "FEATURES scroll multipage", "FEATURES scroll newpage",
        "FEATURES scroll multipage newpage"};
    PrpRequest create = {.action = PRP_NEWPAGE}, close = {.action = PRP_CLOSE};
    PrpRequest list = {.action = PRP_LIST};
    int i, j, before;

    for (i = 0; i < 4; i++) {
        for (j = PRP_ALLOW; j <= PRP_SAMEPAGE; j++) {
            int allowed = (i & 1) && (!(i & 2) || j == PRP_ALLOW);

            open_pages(features[i], j);
            assert(prp_request(&session, &close, now));
            assert(!prp_request(&session, &list, now));
            expect("LIST\n");
            line("PAGES 1");
            line("PAGE 0 /retained");
            assert(prp_ready(&session) && !strcmp(session.page.url, "/retained"));
            assert((!prp_request(&session, &create, now)) == allowed);
            if (allowed) {
                assert(prp_request(&session, &create, now));
                expect("NEWPAGE\n");
                line("ERROR too many pages");
                assert(prp_ready(&session) && session.page_count == 1);
            }
            assert(!session.queued);
            prp_dispose(&session);
        }
    }

    open_pages(features[3], PRP_ALLOW);
    line("PAGE 9 /popup");
    expect("LIST\n");
    assert(session.page.id == 0);
    page_snapshot(9);
    assert(session.page.id == 9);
    line("PAGES 2");
    line("PAGE 0 /first");
    assert(session.batch && session.page_count == 2 && session.page.id == 9);
    line("PAGE 9 /other");
    assert(session.page.id == 9 && session.page.x == 4 && session.page.forward);
    assert(!prp_select_page(&session, 0) && session.page.focus == 0);
    assert(!prp_request(&session, &(PrpRequest){.action = PRP_REFRESH}, now));
    expect("REFRESH 0\n");
    page_snapshot(9);
    assert(!prp_ready(&session) && session.page.id == 0 && session.page.focus == 0);
    snapshot(1);
    assert(prp_ready(&session));
    assert(!prp_request(&session, &close, now));
    expect("CLOSE 0\n");
    line("ERROR 0 cannot close the last page");
    assert(prp_ready(&session) && session.page_count == 2 && session.error[0]);
    for (i = 10; i <= 15; i++) {
        assert(!prp_request(&session, &create, now));
        expect("NEWPAGE\n");
        if (i == 15) {
            line("PAGE 19 /racing");
            expect("CLOSE 19\n");
            page_snapshot(19);
            assert(session.creating && session.page_count == 7);
        }
        page_line("PAGE %d about:blank", i);
        assert(session.page.id != i && !prp_ready(&session));
        page_snapshot(i);
        assert(session.page.id == i && prp_ready(&session));
    }
    expect("PREFER newpage block\n");
    assert(session.page_count == 8 && session.offer.popup == PRP_ALLOW);
    assert(prp_request(&session, &create, now));
    before = frames;
    line("PAGE 20 /racing");
    expect("CLOSE 20\n");
    page_snapshot(20);
    assert(frames == before && !prp_find_page(&session, 20));
    line("PAGES 8");
    line("PAGE 0 /first");
    for (i = 9; i <= 15; i++) {
        page_line("PAGE %d /other", i);
    }
    line("PAGES 9");
    line("PAGE 0 /first");
    line("PAGE 1 /extra");
    for (i = 9; i <= 15; i++) {
        page_line("PAGE %d /other", i);
    }
    expect("CLOSE 1\n");
    assert(session.page_count == 8 && session.page.id == 15);
    assert(!prp_request(&session, &close, now));
    expect("CLOSE 15\n");
    assert(session.page_count == 8 && !prp_can_manage(&session, PRP_NEWPAGE));
    line("PAGES 7");
    line("PAGE 0 /first");
    for (i = 9; i <= 14; i++) {
        page_line("PAGE %d /other", i);
    }
    expect("PREFER newpage allow\n");
    assert(!prp_find_page(&session, 15) && session.page.id == 14
           && session.page.complete);
    assert(prp_can_manage(&session, PRP_NEWPAGE));
    assert(!prp_popup_policy(&session, PRP_SAMEPAGE));
    expect("PREFER newpage samepage\n");
    assert(!prp_can_manage(&session, PRP_NEWPAGE));
    assert(!prp_request(&session, &(PrpRequest){.action = PRP_REFRESH}, now));
    line("PING");
    line("PAGES 1");
    line("PAGE 0 /first");
    expect("PONG\n");
    assert(!session.queued && session.page.id == 0);
    line("PAGES 2");
    line("PAGE 0 /first");
    assert(receive("PAGE 0 /duplicate") && !session.batch && session.state == PRP_LOST);

    open_pages(features[1], PRP_ALLOW);
    line("PAGE 42 about:blank");
    expect("LIST\n");
    page_snapshot(42);
    line("PING");
    line("PAGES 1");
    line("PAGE 42 about:blank");
    expect("PONG\n");
    assert(!session.queued);
    assert(session.page_count == 1 && session.page.id == 42 && prp_ready(&session));
    line("PAGES 2");
    assert(receive("TITLE 42 interrupted") && !session.batch);
    open_pages(features[3], PRP_ALLOW);
    assert(receive("PAGES 2147483647") && !session.batch);
    assert(!strcmp(session.error, "Too many PRP pages"));
    open_pages(features[3], PRP_ALLOW);
    line("PAGES 1");
    prp_tick(&session, now + 30000);
    assert(session.state == PRP_LOST && !session.batch);
    prp_dispose(&session);
}

static void
partial_begin_features(const char *features)
{
    PrpOffer o = offer;
    size_t n;

    o.features |= PRP_F_MULTIPAGE | PRP_F_PARTIAL | PRP_F_SEARCH | PRP_F_UPDATES
                  | PRP_F_SELECTION;
    o.updates = 4;
    assert(!prp_begin(&session, &o, NULL, sink, &session, now));
    assert(!prp_opened(&session, now));
    expect("HELLO 1 1 1 1.0\n");
    expect("FEATURES scroll multipage partial search updates selection\n");
    while (prp_output(&session, &n)) {
        prp_sent(&session, n, now);
    }
    line("SESSION fixture");
    line(features);
    line("FORMATS gif");
    line("PAGE 0 about:blank");
}

static void
partial_begin(void)
{
    partial_begin_features("FEATURES scroll multipage partial search updates");
}

static void
partial_snapshot(int count)
{
    int i;

    line("TITLE 0");
    line("HISTORY 0 0 1");
    line("SIZE 0 40 60 1 2 3");
    for (i = 0; i < count; i++) {
        line("FRAME 0 gif 1 1 35 0 0");
        body();
    }
    line("MAP 0 0");
    line("FOCUS 0 none");
    if (session.features & PRP_F_SELECTION) {
        line("SELECTION 0 0");
    }
    line("STATUS 0 0 /partial");
}

static void
get_selection(void)
{
    assert(!prp_request(&session, &(PrpRequest){.action = PRP_GETSELECTION}, now));
    expect("GETSELECTION 0\n");
    assert(!session.page.waiting && !prp_ready(&session));
}

static void
selection_session(void)
{
    partial_begin_features("FEATURES scroll multipage partial updates selection");
    page_snapshot(0);
    assert(prp_ready(&session) && session.page.selection_bytes == 5);
}

static int selection_headers;

static void
selection_trace(const char *line, size_t length)
{
    assert(length == 8 && !memcmp(line, "TEXT 0 ", 7));
    selection_headers++;
}

static void
unexpected_image(const PrpImage *image, size_t length, int failed)
{
    (void)image;
    (void)length;
    (void)failed;
    assert(0 && "Selection text was traced as an image");
}

static void
test_selection(void)
{
    static const char block[4096];
    PrpRequest r = {.action = PRP_GETSELECTION};
    PrpSession *s = &session;
    size_t i, capacity;

    partial_begin();
    page_snapshot(0);
    assert(prp_request(s, &r, now));
    assert(!s->queued && prp_ready(s));
    prp_dispose(s);

    partial_begin_features("FEATURES selection");
    snapshot(0);
    get_selection();
    line("ERROR 0 selection too large");
    assert(prp_ready(s) && !strcmp(s->error, "selection too large"));
    prp_dispose(s);

    selection_session();
    get_selection();
    line("CHANGED 0");
    partial_snapshot(0);
    assert(!prp_ready(s) && !s->page.selection_bytes);
    s->trace_received = selection_trace;
    s->trace_image = unexpected_image;
    line("TEXT 0 7");
    assert(prp_binary_length(s) == 7);
    assert(!prp_receive(s, 1, selected, 5, 0, now));
    assert(!selection_reads && !prp_ready(s));
    assert(!prp_receive(s, 1, selected + 5, 2, 1, now));
    assert(selection_reads == 1 && prp_ready(s));
    get_selection();
    line("TEXT 0 0");
    assert(selection_reads == 2 && prp_ready(s) && selection_headers == 2);
    s->trace_received = NULL;
    s->trace_image = NULL;
    get_selection();
    line("ERROR 0 selection failed");
    assert(prp_ready(s) && !strcmp(s->error, "selection failed"));
    get_selection();
    line("TEXT 0 1048577");
    capacity = s->capacity;
    for (i = 0; i < PRP_SELECTION_MAX; i += sizeof(block)) {
        assert(!prp_receive(s, 1, block, sizeof(block), 0, now));
    }
    assert(!prp_receive(s, 1, "x", 1, 1, now));
    assert(s->capacity == capacity && prp_ready(s) && *s->error
           && selection_reads == 2);
    r.action = PRP_SELECTALL;
    assert(!prp_request(s, &r, now));
    expect("SELECTALL 0\n");
    page_snapshot(0);
    r.action = PRP_SELECTALL_DOCUMENT;
    assert(!prp_request(s, &r, now));
    expect("SELECTALL 0 document\n");
    page_snapshot(0);
    r.action = PRP_CLEARSELECTION;
    assert(!prp_request(s, &r, now));
    expect("CLEARSELECTION 0\n");
    partial_snapshot(0);
    assert(!s->page.selection_bytes);
    line("PAGE 9 /popup");
    expect("LIST\n");
    page_snapshot(9);
    assert(prp_find_page(s, 9)->selection_bytes == 5
           && !prp_find_page(s, 0)->selection_bytes);
    prp_dispose(s);

    selection_session();
    assert(receive("TEXT 0 0"));
    selection_session();
    assert(receive("SELECTION 0 5"));
    selection_session();
    line("FOCUS 0 none");
    line("SELECTION 0 5");
    assert(receive("SELECTION 0 5"));
    selection_session();
    get_selection();
    assert(receive("TEXT 1 0"));
    selection_session();
    get_selection();
    s->trace_received = selection_trace;
    s->trace_image = unexpected_image;
    line("TEXT 0 2");
    assert(prp_receive(s, 1, "x", 1, 1, now));
    assert(selection_headers == 3);
    selection_session();
    get_selection();
    line("TEXT 0 1");
    assert(prp_receive(s, 1, "\xff", 1, 1, now));
    selection_session();
    get_selection();
    line("TEXT 0 1");
    assert(receive("PING"));
    selection_session();
    get_selection();
    prp_tick(s, now + 30000);
    assert(s->state == PRP_LOST && selection_reads == 2);
    selection_session();
    line("CHANGED 0");
    line("TITLE 0");
    line("HISTORY 0 0 1");
    line("SIZE 0 40 60 1 2 3");
    line("MAP 0 0");
    line("FOCUS 0 none");
    assert(receive("STATUS 0 0 /partial"));
    prp_dispose(s);
}

static void
test_dialogs(void)
{
    static const char *const invalid[] = {"DIALOG 0 -1 alert null",
                                          "DIALOG 0 1 unknown null",
                                          "DIALOG 0 1 alert",
                                          "DIALOG 0 1 alert null bad\\x",
                                          "DIALOG 0 1 confirm null bad\\",
                                          "DIALOGDEFAULT 0 2 late"};
    PrpSession *s = &session;
    const PrpDialog *d;
    PrpRequest nav = {.action = PRP_NAV, .text = "/dialogs"};
    size_t i;

    open_session(NULL);
    answer(0);
    snapshot(0);
    assert(!prp_request(s, &nav, now));
    expect("NAV 0 /dialogs\n");
    line("STATUS 0 1 /dialogs");
    line("DIALOG 0 0 prompt https://example.org:8080  Hello\\r\\n\\\\n ");
    assert(!prp_ready(s) && !prp_dialog(s));
    assert(prp_dialog_reply(s, 0, 0, 1, "", now));
    line("DIALOGDEFAULT 0 0  A \\\\ B\\n ");
    d = prp_dialog(s);
    assert(d && d->type == PRP_PROMPT && !strcmp(d->origin, "https://example.org:8080")
           && !strcmp(d->message, " Hello\r\n\\n ") && !strcmp(d->value, " A \\ B\n "));
    now += 31000;
    prp_tick(s, now);
    line("PING");
    expect("PONG\n");
    assert(prp_dialog_reply(s, 0, 1, 1, "", now));
    assert(prp_dialog_reply(s, 0, 0, 0, "bad", now));
    assert(prp_dialog_reply(s, 0, 0, 1, "\xff", now));
    assert(!prp_dialog_reply(s, 0, 0, 1, "  A\\n\r\n ", now));
    expect("DIALOGREPLY 0 0 ok   A\\\\n\\r\\n \n");
    assert(!prp_dialog(s) && !prp_ready(s) && prp_dialog_reply(s, 0, 0, 1, "", now));
    prp_tick(s, now + 1);
    snapshot(0);
    line("DIALOG 0 1 alert null");
    assert(!prp_ready(s) && !*prp_dialog(s)->message);
    assert(prp_dialog_reply(s, 0, 1, 1, "bad", now));
    assert(!prp_dialog_reply(s, 0, 1, 1, NULL, now));
    expect("DIALOGREPLY 0 1 ok\n");
    snapshot(0);
    line("DIALOG 0 2 prompt null");
    line("DIALOGDEFAULT 0 2");
    assert(!*prp_dialog(s)->value);
    assert(!prp_dialog_reply(s, 0, 2, 1, "", now));
    expect("DIALOGREPLY 0 2 ok\n");
    snapshot(0);
    assert(!prp_request(s, &nav, now));
    expect("NAV 0 /dialogs\n");
    line("STATUS 0 1 /dialogs");
    line("DIALOG 0 3 confirm null Stop?");
    assert(!prp_request(s, &(PrpRequest){.action = PRP_STOP}, now));
    expect("STOP 0\n");
    line("DIALOGEND 0 3");
    assert(!prp_dialog(s) && !s->queued);
    snapshot(0);
    prp_dispose(s);

    open_pages("FEATURES scroll multipage", PRP_BLOCK);
    line("PAGE 9 /popup");
    expect("LIST\n");
    page_snapshot(9);
    line("PAGES 2");
    line("PAGE 0 /first");
    line("PAGE 9 /other");
    line("DIALOG 9 10 confirm null First");
    line("DIALOG 0 11 prompt null Second");
    line("DIALOGDEFAULT 0 11");
    assert(prp_dialog(s)->page == 9 && prp_dialog_reply(s, 0, 11, 0, NULL, now));
    line("DIALOGEND 9 99");
    assert(prp_dialog(s)->id == 10);
    line("PAGES 1");
    line("PAGE 0 /first");
    assert(prp_dialog(s)->id == 11);
    assert(!prp_dialog_reply(s, 0, 11, 0, NULL, now));
    expect("DIALOGREPLY 0 11 cancel\n");
    line("DIALOG 0 12 alert null Goodbye");
    prp_closed(s);
    assert(!prp_dialog(s));
    prp_dispose(s);

    for (i = 0; i < sizeof(invalid) / sizeof(*invalid); i++) {
        open_session(NULL);
        answer(0);
        assert(receive(invalid[i]) < 0 && !s->dialog_count);
    }
    open_session(NULL);
    answer(0);
    line("DIALOG 0 4 prompt null");
    assert(receive("PING") < 0);
    open_session(NULL);
    answer(0);
    line("DIALOG 0 5 prompt null");
    assert(receive("DIALOGDEFAULT 0 6 wrong") < 0);
    open_session(NULL);
    answer(0);
    line("DIALOG 0 6 prompt null");
    prp_tick(s, now + 30000);
    assert(s->state == PRP_LOST && !s->dialog_count);
    prp_dispose(s);
}

static void
test_challenges(void)
{
    PrpSession *s = &session;
    PrpRequest nav = {.action = PRP_NAV, .text = "/login"};

    partial_begin();
    page_snapshot(0);
    line("AUTHREQ 0 basic Test realm");
    line("UPLOAD 0 grant /upload");
    assert(prp_ready(s) && prp_auth_reply(s, 0, NULL, NULL, now));
    s->features |= PRP_F_AUTH | PRP_F_UPLOAD;
    line("AUTHREQ 4 basic Unknown");
    line("UPLOAD 4 grant /other");
    line("AUTHREQ 0 other Wrong");
    assert(prp_ready(s) && prp_auth_reply(s, 0, NULL, NULL, now));
    assert(!prp_request(s, &nav, now));
    expect("NAV 0 /login\n");
    line("STATUS 0 1 /login");
    line("AUTHREQ 0 basic Test realm");
    prp_tick(s, now + 31000);
    assert(s->page.auth_pending && !prp_ready(s));
    line("PING");
    expect("PONG\n");
    assert(prp_auth_reply(s, 1, "a", "b", now));
    assert(prp_auth_reply(s, 0, "a:b", "c", now));
    assert(prp_auth_reply(s, 0, "a", "b\nc", now));
    assert(!s->queued);
    assert(!prp_auth_reply(s, 0, "a", "b :c", now));
    expect("AUTH 0 basic a:b :c\n");
    assert(!*s->output && prp_auth_reply(s, 0, NULL, NULL, now));
    partial_snapshot(0);
    line("AUTHREQ 0 basic Other realm");
    assert(!prp_auth_reply(s, 0, NULL, NULL, now));
    expect("AUTH 0 basic\n");
    partial_snapshot(0);
    line("UPLOAD 0 grant /upload");
    line("STATUS 0 1 /pending");
    line("AUTHREQ 0 basic Pending");
    assert(!prp_request(s, &(PrpRequest){.action = PRP_STOP}, now));
    expect("STOP 0\n");
    assert(!s->page.auth_pending && prp_auth_reply(s, 0, "a", "b", now));
    partial_snapshot(0);
    assert(s->page.upload_pending && !prp_ready(s));
    prp_closed(s);
    assert(!s->page.upload_pending && !s->page.auth_pending);
    prp_dispose(s);
}

static void
test_input_search(void)
{
    PrpSession *s = &session;
    PrpRequest r = {
        .action = PRP_DOWN, .button = 2, .count = 3, .modifiers = PRP_SHIFT | PRP_META};
    PrpRequest key = {.action = PRP_KEY, .text = "a", .modifiers = PRP_CTRL};

    partial_begin();
    page_snapshot(0);
    partial_snapshot(0);
    assert(prp_request(s, &key, now));
    assert(!prp_request(s, &r, now));
    expect("DOWN 0 0 0 2 3 shift meta\n");
    assert(!prp_ready(s) && !s->page.waiting && prp_request(s, &r, now));
    assert(!prp_request(s, &(PrpRequest){.action = PRP_MOUSE}, now));
    expect("MOUSE 0 0 0\n");
    r.action = PRP_UP;
    r.count = 1;
    assert(prp_request(s, &r, now));
    r.count = 3;
    assert(!prp_request(s, &r, now));
    expect("UP 0 0 0 2 3 shift meta\n");
    assert(!prp_ready(s) && s->page.waiting);
    partial_snapshot(0);
    assert(prp_request(s, &r, now));
    r.action = PRP_CLICK;
    r.x = 1;
    assert(prp_request(s, &r, now));
    r.x = 0;
    assert(!prp_request(s, &r, now));
    expect("CLICK 0 0 0 2 3 shift meta\n");
    partial_snapshot(0);
    s->page.focus = 0;
    assert(!prp_request(s, &key, now));
    expect("KEY 0 a ctrl\n");
    assert(prp_ready(s));
    assert(!prp_request(s, &(PrpRequest){.action = PRP_TYPE, .text = "a b"}, now));
    expect("TYPE 0 a b\n");
    assert(prp_ready(s));
    r = (PrpRequest){.action = PRP_SEARCH, .text = "a b"};
    s->features &= ~PRP_F_SEARCH;
    assert(prp_request(s, &r, now));
    s->features |= PRP_F_SEARCH;
    assert(!prp_request(s, &r, now));
    expect("SEARCH 0 a b\n");
    line("NOMATCH 0");
    assert(prp_ready(s) && s->page.no_match);
    assert(!prp_request(s, &r, now));
    expect("SEARCH 0 a b\n");
    line("MATCH 0 1 3");
    assert(!prp_ready(s));
    partial_snapshot(0);
    assert(prp_ready(s) && s->page.match == 1 && s->page.matches == 3);
    r.action = PRP_CLEAR;
    r.text = NULL;
    assert(!prp_request(s, &r, now));
    expect("CLEAR 0\n");
    assert(!prp_ready(s));
    partial_snapshot(0);
    assert(!prp_request(s, &r, now));
    expect("CLEAR 0\n");
    assert(prp_ready(s) && !s->page.matches && !s->page.no_match);
    prp_dispose(s);
}

static void
test_page_recovery(void)
{
    PrpRequest full = {.action = PRP_REFRESH, .full = 1};
    PrpPage *p;

    partial_begin();
    page_snapshot(0);
    line("PAGES 2");
    line("PAGE 0 /first");
    line("PAGE 73 /discovered");
    p = prp_find_page(&session, 73);
    assert(p && p->need_full && !p->waiting && !session.queued);
    assert(!prp_select_page(&session, 73));
    assert(!prp_request(&session, &full, now));
    expect("REFRESH 73 full\n");
    line("TITLE 73 Missing");
    line("HISTORY 73 0 0");
    line("SIZE 73 1 1 0");
    line("MAP 73 0");
    line("FOCUS 73 none");
    line("STATUS 73 0 /missing");
    assert(prp_ready(&session) && session.page.need_full && !session.queued);
    assert(!prp_request(&session, &full, now));
    expect("REFRESH 73 full\n");
    page_snapshot(73);
    assert(prp_ready(&session) && !session.page.need_full);
    assert(!prp_select_page(&session, 0));
    assert(!prp_request(&session, &full, now));
    expect("REFRESH 0 full\n");
    line("CHANGED 0");
    partial_snapshot(1);
    assert(!prp_ready(&session) && session.page.recovering);
    line("TITLE 0 replace");
    line("HISTORY 0 0 0");
    line("SIZE 0 1 1 0");
    line("FRAME 0 gif 1 1 35");
    assert(!prp_receive(&session, 1, gif, 5, 0, now));
    assert(!prp_select_page(&session, 73));
    assert(!prp_receive(&session, 1, gif + 5, sizeof(gif) - 5, 1, now));
    line("MAP 0 0");
    line("FOCUS 0 none");
    line("STATUS 0 0 /other");
    assert(prp_ready(&session) && session.page.id == 73);
    p = prp_find_page(&session, 0);
    assert(p && !p->recovering && !p->waiting && !session.queued);
    assert(!prp_select_page(&session, 0));
    assert(!prp_request(&session, &full, now));
    expect("REFRESH 0 full\n");
    line("ERROR 0 rejected");
    assert(prp_ready(&session) && !session.page.recovering);
    line("CHANGED 0");
    assert(!prp_select_page(&session, 73));
    assert(!prp_select_page(&session, 0));
    partial_snapshot(0);
    assert(prp_ready(&session));
    assert(!prp_select_page(&session, 73));
    assert(receive("FRAME 0 gif 1 1 35 1 0") && session.state == PRP_LOST);
    prp_dispose(&session);
}

static void
test_partial(void)
{
    PrpRequest refresh = {.action = PRP_REFRESH};
    PrpRequest resize = {.action = PRP_VIEW, .view = {2, 2, 100}};
    PrpOffer image = offer;
    int before;

    partial_begin();
    assert(receive("FRAME 0 gif 1 1 35 0 0") && session.state == PRP_LOST);
    partial_begin();
    page_snapshot(0);
    assert(prp_update_rate(&session, -1) && prp_update_rate(&session, 31));
    assert(!session.queued && !prp_update_rate(&session, 0));
    expect("PREFER updates off\n");
    assert(!prp_update_rate(&session, 1));
    expect("PREFER updates 1\n");
    assert(!prp_update_rate(&session, 30));
    expect("PREFER updates 30\n");
    assert(prp_ready(&session));
    before = frames;
    line("CHANGED 0");
    assert(!prp_ready(&session));
    partial_snapshot(0);
    assert(prp_ready(&session) && !session.queued && frames == before);
    assert(!session.page.title[0] && session.page.x == 2 && session.page.y == 3);
    assert(!prp_request(&session, &refresh, now));
    expect("REFRESH 0\n");
    line("CHANGED 0");
    partial_snapshot(2);
    assert(!prp_ready(&session) && session.page.refreshing && frames == before + 2);
    partial_snapshot(0);
    assert(prp_ready(&session) && !session.page.refreshing);
    line("PAGE 9 /other");
    expect("LIST\n");
    page_snapshot(9);
    line("PAGES 2");
    line("PAGE 0 /partial");
    line("PAGE 9 /other");
    assert(!prp_zoom(&session, 125, now));
    expect("PREFER scale 1.25\n");
    page_snapshot(9);
    assert(!prp_ready(&session) && prp_find_page(&session, 9)->view.percent == 125);
    page_snapshot(0);
    assert(prp_ready(&session) && session.page.view.percent == 125 && !session.queued);
    image.quality++;
    assert(!prp_prefer(&session, &image, now));
    expect("PREFER quality 76\n");
    expect("REFRESH 0\n");
    page_snapshot(0);
    assert(prp_ready(&session) && prp_find_page(&session, 9)->need_full);
    assert(receive("FRAME 9 gif 1 1 35 0 0") && session.state == PRP_LOST);
    partial_begin();
    page_snapshot(0);
    assert(receive("FRAME 0 gif 1 1 35 1 0") && !session.input);
    partial_begin();
    line("TITLE 0 incomplete");
    line("HISTORY 0 0 0");
    line("SIZE 0 1 1 0");
    line("MAP 0 0");
    line("FOCUS 0 none");
    assert(receive("STATUS 0 0 /no-picture") && session.state == PRP_LOST);
    partial_begin();
    page_snapshot(0);
    line("CHANGED 0");
    line("FRAME 0 gif 1 1 35 0 0");
    reject_frame = 2;
    assert(prp_receive(&session, 1, gif, sizeof(gif), 1, now));
    assert(session.state == PRP_LOST && !session.input && !session.page_count
           && strstr(session.error, "Out of memory"));
    reject_frame = 0;
    partial_begin();
    page_snapshot(0);
    assert(!prp_request(&session, &resize, now));
    expect("VIEW 0 2 2 1.0\n");
    assert(receive("FRAME 0 gif 1 1 35 0 0"));
    partial_begin();
    page_snapshot(0);
    line("CHANGED 0");
    prp_tick(&session, now + 30000);
    assert(session.state == PRP_LOST);
    prp_dispose(&session);
}

static void
resume_offer(const PrpResume *saved)
{
    PrpOffer o = offer;
    size_t n;

    o.features = PRP_F_ALL;
    o.view = (PrpView){400, 300, 125};
    assert(!prp_resume(&session, &o, saved, sink, &session, now));
    assert(!prp_opened(&session, now));
    expect("HELLO 1 400 300 1.25 1234\n");
    expect(
        "FEATURES scroll multipage partial resume search updates newpage auth upload selection\n");
    while (prp_output(&session, &n)) {
        prp_sent(&session, n, now);
    }
}

static void
test_resume(void)
{
    PrpOffer o = offer;
    PrpResume saved;
    PrpRequest nav = {.action = PRP_NAV, .text = "/do-not-replay"};
    size_t n;
    int i;

    o.features = PRP_F_ALL;
    assert(!prp_begin(&session, &o, NULL, sink, &session, now));
    assert(!prp_opened(&session, now));
    while (prp_output(&session, &n)) {
        prp_sent(&session, n, now);
    }
    line("SESSION 1234");
    line("FEATURES scroll multipage resume auth upload");
    line("FORMATS gif");
    line("PAGE 0 /first");
    snapshot(1);
    line("PAGES 8");
    for (i = 0; i < 8; i++) {
        page_line("PAGE %d /other", i);
    }
    for (i = 1; i < 8; i++) {
        page_snapshot(i);
    }
    assert(!prp_select_page(&session, 3));
    assert(!prp_request(&session, &nav, now));
    line("AUTHREQ 3 basic Realm");
    line("UPLOAD 2 grant /upload");
    prp_closed(&session);
    saved = session.resume;
    assert(saved.count == 8 && saved.pages[0].id == 3 && !session.queued
           && !session.page_count && !session.input);
    resume_offer(&saved);
    line("SESSION 1234");
    line("FEATURES scroll partial");
    line("FORMATS gif");
    line("PAGES 8");
    for (i = 0; i < 8; i++) {
        page_line("PAGE %d /returned", i);
    }
    assert(!session.queued && session.page.id == 3 && !session.page.complete);
    for (i = 0; i < 8; i++) {
        assert(!prp_ready(&session));
        page_snapshot(i);
    }
    assert(!prp_can_manage(&session, PRP_CLOSE));
    assert(prp_ready(&session) && !session.queued && session.page.view.percent == 100
           && session.page.view.width == 1 && session.page.id == 3
           && !session.page.auth_pending
           && !prp_find_page(&session, 2)->upload_pending);
    prp_closed(&session);
    assert(!session.resume.count && !*session.resume.id);

    resume_offer(&saved);
    line("ERROR resume failed");
    assert(session.state == PRP_CLOSING && !*session.resume.id);
    prp_closed(&session);
    assert(!strcmp(session.error, "resume failed"));
    resume_offer(&saved);
    assert(receive("SESSION different") && !*session.resume.id);
    resume_offer(&saved);
    line("SESSION 1234");
    line("FEATURES multipage resume");
    line("FORMATS gif");
    assert(receive("PAGES 33") && !session.batch && !session.resume.count);
    resume_offer(&saved);
    line("SESSION 1234");
    line("FEATURES scroll resume");
    line("FORMATS gif");
    line("PAGES 1");
    line("PAGE 0 /only");
    page_snapshot(0);
    assert(prp_ready(&session) && session.page.id == 0);
    line("SHUTDOWN resumed");
    prp_closed(&session);
    assert(!session.resume.count && !*session.resume.id
           && !strcmp(session.error, "resumed"));
    resume_offer(&saved);
    prp_closed(&session);
    assert(!session.resume.count && !*session.resume.id);
    resume_offer(&saved);
    prp_tick(&session, now + 10000);
    assert(session.state == PRP_LOST && !*session.resume.id);
    resume_offer(&saved);
    prp_quit(&session, now);
    assert(session.state == PRP_DISCONNECTED && !*session.resume.id && !session.queued);
    open_session(NULL);
    prp_dispose(&session);
}

static void
test_clock(void)
{
    PrpRequest r = {.action = PRP_SCROLL};

    now = UINT32_MAX - 9000;
    open_session(NULL);
    prp_tick(&session, now + 10000);
    assert(session.state == PRP_LOST);
    open_session(NULL);
    answer(0);
    snapshot(0);
    assert(prp_ready(&session) && !session.scroll && prp_request(&session, &r, now));
    assert(prp_request(&session, &(PrpRequest){.action = PRP_WHEEL, .dy = 48}, now));
    line("SIZE 0 20 40 1");
    assert(prp_ready(&session) && !session.page.width);
    prp_tick(&session, now + 59999);
    assert(!session.queued);
    now += 60000;
    prp_tick(&session, now);
    expect("PING\n");
    line("PONG");
    prp_tick(&session, now + 30000);
    assert(prp_ready(&session));
    r.action = PRP_BACK;
    assert(!prp_request(&session, &r, now));
    expect("BACK 0\n");
    prp_tick(&session, now + 30000);
    assert(session.state == PRP_LOST);
    open_session(NULL);
    answer(1);
    snapshot(0);
    now += 60000;
    prp_tick(&session, now);
    expect("PING\n");
    prp_tick(&session, now + 30000);
    assert(session.state == PRP_LOST);
    open_session(NULL);
    answer(1);
    snapshot(1);
    r.action = PRP_TYPE;
    r.text = "private";
    assert(!prp_request(&session, &r, now));
    prp_sent(&session, 2, now);
    prp_closed(&session);
    assert(session.state == PRP_LOST && !session.queued);
    open_session(NULL);
    answer(1);
    snapshot(0);
    assert(!session.queued);
    prp_quit(&session, now);
    prp_quit(&session, now);
    expect("QUIT\n");
    prp_tick(&session, now + 2000);
    assert(session.state == PRP_DISCONNECTED && !session.input);
    open_session(NULL);
    answer(1);
    snapshot(0);
    line("SHUTDOWN maintenance");
    assert(!session.queued && session.state == PRP_CLOSING);
    prp_closed(&session);
    assert(!strcmp(session.error, "maintenance"));
    prp_dispose(&session);
}

int
main(void)
{
    test_lines();
    test_level2_lines();
    test_level2_offer();
    test_navigation();
    test_stop();
    test_sample_size();
    test_pixel_storage();
    test_live_preferences();
    test_failures();
    test_pages();
    test_page_recovery();
    test_partial();
    test_input_search();
    test_challenges();
    test_selection();
    test_dialogs();
    test_resume();
    test_clock();
    puts("PRP protocol and session checks passed");
    return 0;
}
