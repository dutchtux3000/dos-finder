/* Optional PRP section 27.1 run with the actual client transport and decoders. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "apps/kyushiki/prp_download.h"
#include "apps/kyushiki/prp_transport.h"
#include "apps/picture/piccodec.h"
#include "platform/plat.h"
#include "prp_reference.h"

#define SERVER "127.0.0.1:4173"

static const CurlWsApi ws = FINDER_CURL_WS_INIT;
static PrpTransport transport;
static PrpDownload download;
static unsigned char *pixels;
static int width, height, samples, frames, downloaded;
static int changes, patches, last_frame_patch;
static PrpMessage last_patch;

int
plat_log_active(void)
{
    return 0;
}

void
plat_mem_info(unsigned long *phys, unsigned long *used)
{
    /* A multi-scan JPEG needs a budget even with logging disabled. */
    assert(phys && used);
    *phys = 16384;
    *used = 5120;
}

static char selection[1024];
static int selection_reads;
static PrpTransfer upload;
static int
consume(void *ctx, const PrpMessage *m, const unsigned char *data)
{
    unsigned char *rgba = NULL;
    int w, h, fmt;

    (void)ctx;
    if (m->kind == PRP_TEXT) {
        assert((size_t)m->count < sizeof(selection));
        if (m->count) {
            memcpy(selection, data, m->count);
        }
        selection[m->count] = 0;
        selection_reads++;
        return 0;
    }
    if (m->kind == PRP_UPLOAD) {
        return prp_upload_offer(&upload, SERVER, 0, m->text);
    }
    if (m->kind == PRP_DOWNLOAD) {
        assert(!strcmp(m->filename, "hello.txt"));
        return prp_download_offer(&download, SERVER, 0, m->text, m->filename,
                                  m->file_size);
    }
    if (m->kind == PRP_CHANGED) {
        changes++;
    }
    if (!data) return 0;
    fmt = m->image.format == PRP_PNG    ? PIC_FMT_PNG
          : m->image.format == PRP_JPEG ? PIC_FMT_JPG
                                        : PIC_FMT_GIF;
    assert(!(fmt == PIC_FMT_JPG ? pic_codec_jpeg : pic_codec_stb)
                .decode(data, m->image.length, fmt, &w, &h, &rgba, NULL));
    assert(w == m->image.width && h == m->image.height);
    if (m->kind == PRP_TEST) {
        assert(w == transport.session.sample.width
               && h == transport.session.sample.height);
        samples |= m->image.format;
        pic_rgba_free(rgba);
    } else {
        assert(m->kind == PRP_FRAME);
        last_frame_patch = m->patch;
        if (m->patch) {
            int y;

            assert(pixels && m->patch_x + w <= width && m->patch_y + h <= height);
            for (y = 0; y < h; y++) {
                memcpy(pixels + ((y + m->patch_y) * width + m->patch_x) * 4,
                       rgba + y * w * 4, w * 4);
            }
            pic_rgba_free(rgba);
            patches++;
            last_patch = *m;
        } else {
            pic_rgba_free(pixels);
            pixels = rgba;
            width = w;
            height = h;
        }
        frames++;
    }
    return 0;
}

static void
pixel(int x, int y, unsigned rgb)
{
    const unsigned char *p;

    assert(pixels && x < width && y < height);
    p = pixels + (y * width + x) * 4;
    if (((unsigned)p[0] << 16 | (unsigned)p[1] << 8 | p[2]) != rgb) {
        fprintf(stderr,
                "%s pixel %d,%d expected %06x got %02x%02x%02x changes=%d frames=%d\n",
                transport.session.page.title, x, y, rgb, p[0], p[1], p[2], changes,
                frames);
        assert(0);
    }
}

static void
await_snapshot(int need_file)
{
    PrpSession *s = &transport.session;
    uint32_t start = plat_msec();

    do {
        int rc = prp_pump(&transport, plat_msec());

        if (rc <= 0 || *s->error) {
            fprintf(stderr, "PRP reference failure: %s\n", s->error);
        }
        assert(rc > 0 && !*s->error);
        if (*download.url) {
            if (!download.attached) {
                assert(!prp_download_start(&download, "C:/FILES", transport.curl, &ws,
                                           NULL));
            }
            rc = prp_download_step(&download);
            assert(rc >= 0);
            if (!rc) {
                downloaded = 1;
            }
        }
        assert((uint32_t)plat_msec() - start < 30000);
        usleep(1000);
    } while (!prp_ready(s) || s->queued || (need_file && !downloaded));
    assert(!s->queued && width == s->page.view.width && height == s->page.view.height);
}

static void
request(PrpRequest r)
{
    int before = frames;

    assert(!prp_request(&transport.session, &r, plat_msec()));
    await_snapshot(0);
    /* Partial snapshots may carry zero or several frames. */
    if (transport.session.features == PRP_F_ALL && r.action != PRP_SAMPLE) {
        assert(pixels);
        return;
    }
    if (frames != before + (r.action != PRP_SAMPLE)) {
        fprintf(stderr, "Unexpected frames on action %d page %d delta %d (%s)\n",
                r.action, transport.session.page.id, frames - before,
                r.action == PRP_NAV ? r.text : "");
    }
    assert(frames == before + (r.action != PRP_SAMPLE));
}

static void
navigate(const char *path)
{
    char url[128];

    snprintf(url, sizeof(url), "http://" SERVER "%s", path);
    request((PrpRequest){.action = PRP_NAV, .text = path});
    assert(!strcmp(transport.session.page.url, url));
}

/* Section 26.5 deliberately offers an unsupported format. Keep the
 * production client's offer validation and response handling intact. */
static CURLcode
offer_ab8(CURL *easy, const void *data, size_t n, size_t *sent, curl_off_t size,
          unsigned flags)
{
    if (n == 12 && !memcmp(data, "FORMATS png\n", n)) {
        data = "FORMATS ab8\n";
    }
    return ws.ws_send(easy, data, n, sent, size, flags);
}

static void
reject_offer(const CurlApi *api)
{
    const PrpOffer offer = {{320, 240, 100}, PRP_PNG, PRP_PNG,  0, 75, 'n',
                            PRP_F_SCROLL,    0,       PRP_ALLOW};
    CurlWsApi unsupported = ws;
    PrpSession *s = &transport.session;
    uint32_t start = plat_msec();

    unsupported.ws_send = offer_ab8;
    assert(!prp_begin(s, &offer, NULL, consume, NULL, start));
    assert(!prp_connect(&transport, api, &unsupported, SERVER, 0, NULL));
    while (prp_pump(&transport, plat_msec()) > 0) {
        assert((uint32_t)plat_msec() - start < 12000);
        usleep(1000);
    }
    assert(s->state == PRP_LOST && !strcmp(s->error, "no common image format"));
    assert(!transport.attached && !transport.multi && !transport.easy);
    prp_transport_dispose(&transport);
}

static void
finish_session(void)
{
    PrpSession *s = &transport.session;
    uint32_t start;
    int rc;

    start = plat_msec();
    prp_quit(s, start);
    do {
        usleep(1000);
        rc = prp_pump(&transport, plat_msec());
    } while (rc > 0);
    assert(!rc && (uint32_t)plat_msec() - start < 2000 && !s->queued);
    prp_transport_dispose(&transport);
    pic_rgba_free(pixels);
    pixels = NULL;
}

static void
manage(PrpAction action)
{
    PrpRequest r = {.action = action};

    assert(!prp_request(&transport.session, &r, plat_msec()));
    await_snapshot(0);
}

static void
expect_resume_rejected(const CurlApi *api, const PrpOffer *offer,
                       const PrpResume *saved)
{
    PrpSession *s = &transport.session;
    uint32_t start = plat_msec();

    assert(!prp_resume(s, offer, saved, consume, NULL, start));
    assert(!prp_connect(&transport, api, &ws, SERVER, 0, NULL));
    while (prp_pump(&transport, plat_msec()) > 0) {
        assert(plat_msec() - start < 12000);
        usleep(1000);
    }
    assert(!strcmp(s->error, "resume failed") && !*s->resume.id);
    prp_transport_dispose(&transport);
}

static void
test_resume(const CurlApi *api)
{
    PrpOffer offer = {{320, 240, 100},
                      PRP_PNG,
                      PRP_PNG,
                      0,
                      75,
                      'n',
                      PRP_F_SCROLL | PRP_F_RESUME | PRP_F_MULTIPAGE,
                      0,
                      PRP_ALLOW};
    PrpSession *s = &transport.session;
    PrpResume saved;
    PrpTransport previous;
    uint32_t start;
    int before, selected;

    assert(!prp_begin(s, &offer, NULL, consume, NULL, plat_msec()));
    assert(!prp_connect(&transport, api, &ws, SERVER, 0, NULL));
    await_snapshot(0);
    assert(s->features == offer.features);
    navigate("/tests/fixture");
    manage(PRP_NEWPAGE);
    selected = s->page.id;
    before = frames;
    prp_closed(s);
    saved = s->resume;
    assert(saved.count == 2);
    prp_transport_dispose(&transport);
    pic_rgba_free(pixels);
    pixels = NULL;

    offer.view = (PrpView){400, 300, 125};
    offer.features |= PRP_F_PARTIAL;
    assert(!prp_resume(s, &offer, &saved, consume, NULL, plat_msec()));
    assert(!prp_connect(&transport, api, &ws, SERVER, 0, NULL));
    await_snapshot(0);
    assert(s->page_count == 2 && s->page.id == selected && frames == before + 2
           && s->page.view.percent == 100 && width == 320 && height == 240
           && s->features == offer.features
           && strstr(s->others[0].url, "/tests/fixture"));
    /* A second connection can take over while the first is still live. */
    previous = transport;
    memset(&transport, 0, sizeof(transport));
    start = plat_msec();
    assert(!prp_resume(s, &offer, &saved, consume, NULL, start));
    assert(!prp_connect(&transport, api, &ws, SERVER, 0, NULL));
    await_snapshot(0);
    while (prp_pump(&previous, plat_msec()) > 0) {
        assert(plat_msec() - start < 12000);
        usleep(1000);
    }
    assert(!strcmp(previous.session.error, "resumed") && !*previous.session.resume.id);
    prp_transport_dispose(&previous);
    finish_session();

    expect_resume_rejected(api, &offer, &saved);
    puts("PRP reconnect, retained pages, fresh frames, takeover and QUIT passed");

    if (getenv("PRP_TEST_EXPIRY")) {
        assert(!prp_begin(s, &offer, NULL, consume, NULL, plat_msec()));
        assert(!prp_connect(&transport, api, &ws, SERVER, 0, NULL));
        await_snapshot(0);
        prp_closed(s);
        saved = s->resume;
        prp_transport_dispose(&transport);
        pic_rgba_free(pixels);
        pixels = NULL;
        sleep(62);
        expect_resume_rejected(api, &offer, &saved);
        puts("PRP expired session rejected after 62 seconds");
    }
}

static void
test_auth_upload(const CurlApi *api)
{
    PrpOffer offer = {{320, 240, 100},
                      PRP_PNG,
                      PRP_PNG,
                      0,
                      75,
                      'n',
                      PRP_F_SCROLL | PRP_F_AUTH | PRP_F_UPLOAD,
                      0,
                      PRP_ALLOW};
    PrpSession *s = &transport.session;
    PrpRequest nav = {.action = PRP_NAV, .text = "/tests/auth"};
    PrpRequest click = {.action = PRP_CLICK, .x = 130, .y = 35};
    const char *problem;
    uint32_t start;
    int i, rc;

    unsigned char denied[320 * 240 * 4];

    for (i = 0; i < 3; i++) {
        assert(!prp_begin(s, &offer, NULL, consume, NULL, plat_msec()));
        assert(!prp_connect(&transport, api, &ws, SERVER, 0, NULL));
        await_snapshot(0);
        assert(s->features == offer.features);
        assert(!prp_request(s, &nav, plat_msec()));
        start = plat_msec();
        while (!s->page.auth_pending) {
            assert(prp_pump(&transport, plat_msec()) > 0
                   && plat_msec() - start < 10000);
            usleep(1000);
        }
        rc = prp_auth_reply(s, 0, i ? "ada" : NULL,
                            i == 2 ? "secret prp"
                            : i    ? "incorrect"
                                   : NULL,
                            plat_msec());
        assert(!rc);
        await_snapshot(0);
        assert(width == 320 && height == 240 && !s->page.auth_pending);
        if (i < 2) {
            if (!i) {
                memcpy(denied, pixels, sizeof(denied));
            } else {
                assert(!memcmp(denied, pixels, sizeof(denied)));
            }
            finish_session();
        } else {
            assert(!strcmp(s->page.title, "PRP Auth")
                   && memcmp(denied, pixels, sizeof(denied)));
        }
    }
    nav.text = "/tests/upload";
    assert(!prp_request(s, &nav, plat_msec()));
    await_snapshot(0);
    assert(!strcmp(s->page.title, "PRP Upload"));
    for (i = 0; i < 2; i++) {
        PrpTransfer replay = {0};

        assert(!prp_request(s, &click, plat_msec()));
        start = plat_msec();
        while (!s->page.upload_pending) {
            assert(prp_pump(&transport, plat_msec()) > 0
                   && plat_msec() - start < 10000);
            usleep(1000);
        }
        replay = upload;
        assert(!prp_upload_start(&upload, i ? NULL : "C:/FILES/hello.txt", api, &ws,
                                 NULL, &problem)
               && !problem);
        while ((rc = prp_transfer_step(&upload)) == 1) {
            assert(prp_pump(&transport, plat_msec()) > 0
                   && plat_msec() - start < 15000);
            usleep(1000);
        }
        assert(!rc && !upload.attached);
        s->page.upload_pending = 0;
        await_snapshot(0);
        assert(!prp_upload_start(&replay, NULL, api, &ws, NULL, &problem));
        while ((rc = prp_transfer_step(&replay)) == 1) {
            assert(plat_msec() - start < 15000);
            usleep(1000);
        }
        assert(rc == -404);
    }
    finish_session();
    puts("PRP Basic challenge, upload, DELETE and grant expiry passed");
}

static void
test_input_search(const CurlApi *api)
{
    PrpOffer offer = {{320, 240, 100},
                      PRP_PNG,
                      PRP_PNG,
                      0,
                      75,
                      'n',
                      PRP_F_SCROLL | PRP_F_PARTIAL | PRP_F_SEARCH | PRP_F_SELECTION,
                      0,
                      PRP_ALLOW};
    PrpSession *s = &transport.session;
    PrpRequest r = {.action = PRP_DOWN, .x = 160, .y = 102, .button = 1, .count = 1};
    int field, top;

    assert(!prp_begin(s, &offer, NULL, consume, NULL, plat_msec()));
    assert(!prp_connect(&transport, api, &ws, SERVER, 0, NULL));
    await_snapshot(0);
    assert(s->features & PRP_F_SEARCH);
    navigate("/tests/fixture");
    assert(!prp_request(s, &r, plat_msec()));
    assert(!prp_request(s, &(PrpRequest){.action = PRP_MOUSE, .x = 161, .y = 102},
                        plat_msec()));
    r.action = PRP_UP;
    request(r);
    pixel(280, 200, 0xff8800);
    navigate("/tests/search");
    assert(s->features & PRP_F_SELECTION);
    r = (PrpRequest){.action = PRP_CLICK, .button = 1, .count = 2, .x = 20, .y = 10};
    assert(!prp_request(s, &r, plat_msec()));
    await_snapshot(0);
    assert(s->page.selection_bytes == 5);
    manage(PRP_GETSELECTION);
    assert(selection_reads == 1 && !strcmp(selection, "alpha"));
    manage(PRP_CLEARSELECTION);
    assert(!s->page.selection_bytes);
    manage(PRP_GETSELECTION);
    assert(selection_reads == 2 && !*selection);
    r.x = 160;
    r.y = 58;
    r.count = 1;
    assert(!prp_request(s, &r, plat_msec()));
    await_snapshot(0);
    field = s->page.focus;
    assert(field >= 0);
    manage(PRP_SELECTALL);
    manage(PRP_GETSELECTION);
    assert(!strcmp(selection, "token"));
    manage(PRP_CLEARSELECTION);
    assert(!s->page.selection_bytes && s->page.focus == field);
    manage(PRP_SELECTALL_DOCUMENT);
    manage(PRP_GETSELECTION);
    assert(strstr(selection, "alpha") && strstr(selection, "wrapped"));
    manage(PRP_CLEARSELECTION);
    navigate("/tests/search");
    r = (PrpRequest){.action = PRP_SEARCH, .text = "alpha"};
    assert(!prp_request(s, &r, plat_msec()));
    await_snapshot(0);
    assert(s->page.match == 1 && s->page.matches == 3);
    manage(PRP_CLEARSELECTION);
    assert(!s->page.selection_bytes && s->page.match == 1 && s->page.matches == 3);
    manage(PRP_PREV);
    assert(s->page.match == 3 && s->page.selection_bytes == 5);
    top = s->page.y;
    assert(top > 0);
    manage(PRP_GETSELECTION);
    assert(!strcmp(selection, "alpha"));
    manage(PRP_CLEARSELECTION);
    assert(!s->page.selection_bytes && s->page.y == top && s->page.match == 3);
    manage(PRP_NEXT);
    assert(s->page.match == 1);
    manage(PRP_CLEAR);
    assert(!s->page.matches);
    r.text = "not found anywhere";
    assert(!prp_request(s, &r, plat_msec()));
    await_snapshot(0);
    assert(s->page.no_match && !s->page.selection_bytes);
    finish_session();
    puts("PRP selection, field focus, off-screen Find and scroll preservation passed");
}

static void
test_updates(const CurlApi *api)
{
    PrpOffer offer = {{320, 240, 100},
                      PRP_PNG,
                      PRP_PNG,
                      0,
                      75,
                      'n',
                      PRP_F_SCROLL | PRP_F_PARTIAL | PRP_F_UPDATES,
                      4,
                      PRP_ALLOW};
    PrpSession *s = &transport.session;
    PrpRequest click = {.action = PRP_CLICK, .x = 140, .y = 32};
    int before;
    uint32_t start;

    assert(!prp_begin(s, &offer, NULL, consume, NULL, plat_msec()));
    assert(!prp_connect(&transport, api, &ws, SERVER, 0, NULL));
    await_snapshot(0);
    assert(s->features == offer.features);
    navigate("/tests/fixture");
    pixel(280, 200, 0xffff00);
    before = patches;
    request((PrpRequest){.action = PRP_CLICK, .x = 160, .y = 102});
    assert(patches == before + 1 && last_patch.patch_x == 90 && last_patch.patch_y == 88
           && last_patch.image.width == 230 && last_patch.image.height == 152);
    pixel(40, 40, 0xff0000);
    pixel(280, 200, 0xff8800);
    before = frames;
    manage(PRP_REFRESH);
    assert(frames == before);
    pixel(280, 200, 0xff8800);
    offer.colors = 16;
    assert(!prp_prefer(s, &offer, plat_msec()));
    await_snapshot(0);
    assert(frames == before + 1 && !last_frame_patch);
    assert(!prp_zoom(s, 125, plat_msec()));
    await_snapshot(0);
    assert(s->page.view.percent == 125 && width == 320 && height == 240);
    assert(!prp_zoom(s, 100, plat_msec()));
    await_snapshot(0);
    offer.colors = 0;
    assert(!prp_prefer(s, &offer, plat_msec()));
    await_snapshot(0);
    navigate("/tests/updates");
    pixel(40, 40, 0xff0000);
    before = changes;
    assert(!prp_request(s, &click, plat_msec()));
    await_snapshot(0);
    start = plat_msec();
    /* Other DOM changes may precede the delayed swatch update. */
    while (changes == before || !prp_ready(s)
           || pixels[4 * (40 * width + 40) + 2] != 255) {
        assert(prp_pump(&transport, plat_msec()) > 0 && !*s->error);
        assert((uint32_t)plat_msec() - start < 10000);
        usleep(1000);
    }
    pixel(40, 40, 0x0000ff);
    assert(!s->queued && !prp_update_rate(s, 0));
    manage(PRP_LIST);
    finish_session();
    puts(
        "PRP partial composite, unchanged refresh, picture reset, zoom and CHANGED passed");
}

static void
test_popup_matrix(const CurlApi *api)
{
    PrpOffer offer = {{320, 240, 100}, PRP_PNG, PRP_PNG,  0, 75, 'n',
                      PRP_F_SCROLL,    0,       PRP_ALLOW};
    PrpSession *s = &transport.session;
    int multi, policy;

    for (multi = 0; multi <= 1; multi++) {
        for (policy = -1; policy <= PRP_SAMEPAGE; policy++) {
            int popup = multi && policy == PRP_ALLOW;
            int create = multi && (policy < 0 || policy == PRP_ALLOW);
            uint32_t start;

            offer.features = PRP_F_SCROLL | (multi ? PRP_F_MULTIPAGE : 0)
                             | (policy < 0 ? 0 : PRP_F_NEWPAGE);
            offer.popup = policy < 0 ? PRP_ALLOW : policy;
            assert(!prp_begin(s, &offer, NULL, consume, NULL, plat_msec()));
            assert(!prp_connect(&transport, api, &ws, SERVER, 0, NULL));
            await_snapshot(0);
            assert(s->features == offer.features);
            navigate("/tests/popup");
            assert(prp_can_manage(s, PRP_NEWPAGE) == create);
            if (create) {
                manage(PRP_NEWPAGE);
                assert(s->page.id == 1 && !strcmp(s->page.url, "about:blank"));
                manage(PRP_LIST);
                assert(s->page_count == 2 && prp_find_page(s, 0));
                manage(PRP_CLOSE);
                assert(s->page_count == 1 && s->page.id == 0);
            }
            manage(PRP_LIST);
            assert(!prp_request(s, &(PrpRequest){.action = PRP_CLICK, .x = 40, .y = 30},
                                plat_msec()));
            await_snapshot(0);
            start = plat_msec();
            while ((uint32_t)plat_msec() - start < 500) {
                assert(prp_pump(&transport, plat_msec()) > 0 && !*s->error);
                usleep(1000);
            }
            await_snapshot(0);
            manage(PRP_LIST);
            assert((s->page.id != 0) == popup && s->page_count == 1 + popup);
            assert(!strcmp(s->page.title, popup || policy == PRP_SAMEPAGE
                                              ? "PRP Popup Child"
                                              : "PRP Popup"));
            if (popup) {
                assert(s->others[0].id == 0);
                assert(strstr(s->page.url, "/tests/popup-child"));
                manage(PRP_CLOSE);
                assert(s->page.id == 0);
                while (s->page_count < PRP_PAGE_LIMIT) {
                    int before = s->page_count;

                    manage(PRP_NEWPAGE);
                    assert(s->page_count == before + 1);
                }
                assert(!prp_can_manage(s, PRP_NEWPAGE)
                       && s->applied_popup == PRP_BLOCK);
                assert(!prp_select_page(s, 0));
                request((PrpRequest){.action = PRP_CLICK, .x = 40, .y = 30});
                manage(PRP_LIST);
                assert(s->page_count == PRP_PAGE_LIMIT);
                assert(!prp_select_page(s, s->others[0].id));
                manage(PRP_CLOSE);
                assert(s->applied_popup == PRP_ALLOW && prp_can_manage(s, PRP_NEWPAGE));
                manage(PRP_NEWPAGE);
                assert(s->page_count == PRP_PAGE_LIMIT && s->page.id > PRP_PAGE_LIMIT);
            }
            finish_session();
        }
    }
    puts("PRP Level 2 page management and popup matrix passed");
}

static void
test_dialogs(void)
{
    static const struct {
        const char *path;
        PrpDialogType type;
        const char *message;
        int ok;
        const char *answer, *title;
    } cases[] = {
        {"/tests/dialogs?open=alert", PRP_ALERT, "Hello\nfrom PRP", 1, NULL,
         "alert \"acknowledged\""},
        {"/tests/dialogs?open=confirm", PRP_CONFIRM, "Continue?", 1, NULL,
         "confirm true"},
        {"/tests/dialogs?open=confirm", PRP_CONFIRM, "Continue?", 0, NULL,
         "confirm false"},
        {"/tests/dialogs?open=prompt", PRP_PROMPT, "Your name?", 1, "", "prompt \"\""},
        {"/tests/dialogs?open=prompt", PRP_PROMPT, "Your name?", 0, NULL,
         "prompt null"},
        /* document.title collapses runs of spaces. The wire test checks exact spacing. */
        {"/tests/dialogs?open=prompt", PRP_PROMPT, "Your name?", 1, "  A\\B  ",
         "prompt \" A\\\\B \""}};
    PrpSession *s = &transport.session;
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        const PrpDialog *d;
        PrpRequest nav = {.action = PRP_NAV, .text = cases[i].path};
        uint32_t start = plat_msec();

        assert(!prp_request(s, &nav, start));
        while (!(d = prp_dialog(s))) {
            assert(prp_pump(&transport, plat_msec()) > 0 && !*s->error);
            assert(plat_msec() - start < 20000);
            usleep(1000);
        }
        assert(d->type == cases[i].type && !strcmp(d->origin, "http://" SERVER));
        assert(!strcmp(d->message, cases[i].message));
        if (d->type == PRP_PROMPT) {
            assert(!strcmp(d->value, "Ada Lovelace"));
        }
        assert(!prp_dialog_reply(s, d->page, d->id, cases[i].ok, cases[i].answer,
                                 plat_msec()));
        await_snapshot(0);
        if (strcmp(s->page.title, cases[i].title)) {
            fprintf(stderr, "Dialog %s got [%s], expected [%s]\n", cases[i].path,
                    s->page.title, cases[i].title);
        }
        assert(!strcmp(s->page.title, cases[i].title));
    }
    puts("PRP alert, confirm and prompt results passed");
}

static void
test_wheel(void)
{
    PrpPage *page = &transport.session.page;
    PrpRequest wheel = {.action = PRP_WHEEL, .x = 620, .y = 90, .dy = 80};

    request((PrpRequest){.action = PRP_VIEW, .view = {1024, 768, 100}});
    navigate("/tests/scroll");
    assert(!page->scrollable);
    pixel(620, 90, 0xa0e0d0);
    request(wheel);
    pixel(620, 90, 0xffcc80);
    request(wheel);
    pixel(620, 90, 0xa0c0ff);
    pixel(100, 90, 0xa0e0d0);
    wheel.dy = -80;
    request(wheel);
    pixel(620, 90, 0xffcc80);
    request((PrpRequest){.action = PRP_WHEEL, .x = 60, .y = 400, .dx = 160});
    pixel(60, 400, 0xffcc80);
    pixel(100, 90, 0xa0e0d0);
    assert(!page->x && !page->y);
}

static void
test_shared(const CurlApi *api, unsigned features)
{
    PrpOffer offer = {{320, 240, 100},
                      PRP_PNG | PRP_JPEG | PRP_GIF,
                      PRP_PNG,
                      0,
                      75,
                      'n',
                      PRP_F_SCROLL,
                      0,
                      PRP_ALLOW};
    PrpSession *s = &transport.session;
    PrpRequest type = {.action = PRP_TYPE, .text = "ab"};
    PrpRequest hello = {.action = PRP_CLICK, .x = 80, .y = 26};
    PrpPage saved;
    char path[4096], body[11];
    FILE *file;
    int format;

    offer.features = features;
    offer.updates = 4;
    frames = samples = downloaded = 0;
    assert(!prp_begin(s, &offer, NULL, consume, NULL, plat_msec()));
    assert(!prp_connect(&transport, api, &ws, SERVER, 0, NULL));
    await_snapshot(0);
    assert(frames == 1 && s->page.id == 0 && !strcmp(s->page.url, "about:blank"));
    assert(s->features == features && s->formats == offer.formats);
    navigate("/tests/fixture");
    assert(!strcmp(s->page.title, "PRP Fixture") && s->page.focus == -1);
    assert(prp_request(s, &type, plat_msec()) && !s->queued);
    pixel(40, 40, 0xff0000);
    pixel(280, 40, 0x00ff00);
    pixel(40, 200, 0x0000ff);
    pixel(280, 200, 0xffff00);
    request((PrpRequest){.action = PRP_CLICK, .x = 160, .y = 132});
    assert(s->page.focus == 1);
    request(type);
    if (features & PRP_F_PARTIAL) {
        uint32_t start = plat_msec();

        /* Level 2 permits TYPE without a reply. Wait for this fixture's
         * visible change, even if a separate CHANGED arrived first. */
        while (!prp_ready(s) || pixels[4 * (40 * width + 280) + 1]) {
            assert(prp_pump(&transport, plat_msec()) > 0 && !*s->error);
            assert(plat_msec() - start < 10000);
            usleep(1000);
        }
    }
    pixel(280, 40, 0);
    request((PrpRequest){.action = PRP_BACKSPACE});
    request((PrpRequest){.action = PRP_ENTER});
    request((PrpRequest){.action = PRP_SCROLL, .y = 160});
    assert(s->page.position_reported && s->page.y == 160);
    pixel(32, 112, 0xff00ff);
    request((PrpRequest){.action = PRP_SCROLL});
    assert(s->page.y == 0);
    navigate("/tests/anchor");
    request((PrpRequest){.action = PRP_CLICK, .x = 40, .y = 20});
    assert(s->page.position_reported && s->page.y == 400 && !s->queued);
    pixel(20, 20, 0xff00ff);
    request((PrpRequest){.action = PRP_VIEW, .view = {640, 480, 100}});
    assert(width == 640 && height == 480);
    navigate("/tests");
    assert(s->page.back && !s->page.forward);
    saved = s->page;
    request((PrpRequest){.action = PRP_BACK});
    assert(s->page.forward && strstr(s->page.url, "/tests/anchor"));
    request((PrpRequest){.action = PRP_FORWARD});
    assert(!strcmp(s->page.url, saved.url) && !s->page.forward && s->page.back);
    request((PrpRequest){.action = PRP_RELOAD});
    assert(!strcmp(s->page.url, saved.url) && s->page.back);
    request((PrpRequest){.action = PRP_REFRESH});
    assert(!strcmp(s->page.url, saved.url) && !s->page.forward);
    saved = s->page;
    for (format = PRP_PNG; format <= PRP_GIF; format <<= 1) {
        request((PrpRequest){
            .action = PRP_SAMPLE, .format = format, .view = {634, 399, 0}});
        assert(!memcmp(&saved, &s->page, sizeof(saved)));
    }
    request((PrpRequest){.action = PRP_SAMPLE, .format = PRP_PNG});
    assert(!memcmp(&saved, &s->page, sizeof(saved)));
    assert(samples == s->formats);
    test_dialogs();
    test_wheel();
    request((PrpRequest){.action = PRP_VIEW, .view = {320, 240, 100}});
    navigate("/tests/download");
    assert(!prp_request(s, &hello, plat_msec()));
    await_snapshot(1);
    assert(!plat_host_path("C:/FILES/hello.txt", path, sizeof(path)));
    file = fopen(path, "rb");
    assert(file && fread(body, 1, sizeof(body), file) == 10
           && !memcmp(body, "hello prp\n", 10));
    assert(!fclose(file));
    if (features == PRP_F_SCROLL) {
        assert(!unlink(path));
    }
    finish_session();
}

void
test_prp_reference(const CurlApi *api)
{
    reject_offer(api);
    test_shared(api, PRP_F_SCROLL);
    test_shared(api, PRP_F_ALL);
    test_resume(api);
    test_updates(api);
    test_input_search(api);
    test_auth_upload(api);
    test_popup_matrix(api);
    puts(
        "PRP Levels 1 and 2 rejection, reference snapshots, input, scroll, history, TEST, download and QUIT passed");
}
