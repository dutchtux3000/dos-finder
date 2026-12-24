#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "host/assoc.h"
#include "platform/plat.h"

static int dos;

int
plat_is_dos(void)
{
    return dos;
}

/* Decision and manifest parsing. Preferences and the chooser stay out. */

static void
set_claim(AssocClaim *c, const char *app, const char *ext, const char *icon)
{
    memset(c, 0, sizeof(*c));
    snprintf(c->app, sizeof(c->app), "%s", app);
    snprintf(c->ext, sizeof(c->ext), "%s", ext);
    if (icon != NULL) {
        snprintf(c->icon, sizeof(c->icon), "%s", icon);
    }
}

static int
find_claim(const AssocClaim *c, int n, const char *app, const char *ext)
{
    int i;

    for (i = 0; i < n; i++) {
        if (strcasecmp(c[i].app, app) == 0 && strcmp(c[i].ext, ext) == 0) {
            return i;
        }
    }
    return -1;
}

static int
count_app(const AssocClaim *c, int n, const char *app)
{
    int i, k;

    k = 0;
    for (i = 0; i < n; i++) {
        if (strcasecmp(c[i].app, app) == 0) {
            k++;
        }
    }
    return k;
}

static void
expect_ext(const char *filename, const char *want)
{
    char ext[APP_EXT_N];

    assoc_ext_of(filename, ext, (int)sizeof(ext));
    assert(strcmp(ext, want) == 0);
}

static void
expect_open(const AssocClaim *claims, int n, const char *filename, const char *saved,
            const char *app, const char *icon)
{
    AssocDecision d;
    char ext[APP_EXT_N], got[APP_ICON_N];
    int named;

    assoc_ext_of(filename, ext, (int)sizeof(ext));
    assoc_decide(claims, n, ext, saved, &d);
    assert(d.kind == ASSOC_OPEN);
    assert(strcmp(d.app, app) == 0);
    assert(strcmp(d.icon, icon) == 0);
    named = assoc_icon_of(claims, n, filename, saved, got, (int)sizeof(got));
    if (icon[0] == '\0') {
        assert(named == 0);
        assert(got[0] == '\0');
    } else {
        assert(named == 1);
        assert(strcmp(got, icon) == 0);
    }
}

static void
letter_list(char *dst, int n, int count)
{
    int i, used;

    dst[0] = '\0';
    used = 0;
    for (i = 0; i < count; i++) {
        if (used + 3 >= n) {
            break;
        }
        if (i > 0) {
            dst[used++] = ',';
        }
        dst[used++] = (char)('A' + i);
        dst[used] = '\0';
    }
}

static void
test_factory(void)
{
    static const char *sound_ext[] = {"WAV", "MP3", "MOD", "S3M", "XM", "MID", "MIDI"};
    static const char *sound_icon[] = {"sound", "sound", "sound", "sound",
                                       "sound", "midi",  "midi"};
    char ext[APP_EXT_N], app[APP_ID_N], icon[APP_ICON_N];
    int i, pictures, sounds, editors, s;

    assert(assoc_factory_count() == 33);
    pictures = 0;
    sounds = 0;
    editors = 0;
    for (i = 0; i < assoc_factory_count(); i++) {
        assoc_factory_row(i, ext, (int)sizeof(ext), app, (int)sizeof(app), icon,
                          (int)sizeof(icon));
        if (strcmp(app, "PICTURE.APP") == 0) {
            pictures++;
            assert(strcmp(icon, "image") == 0);
        } else if (strcmp(app, "SOUND.APP") == 0) {
            sounds++;
        } else if (strcmp(app, "VIDEO.APP") == 0) {
            assert(strcmp(icon, "movie") == 0);
            assert(strcmp(ext, "DAT") != 0);
        } else if (strcmp(app, "EDITOR.APP") == 0) {
            editors++;
            assert(strcmp(icon, "document") == 0);
        } else {
            assert(0);
        }
    }
    assert(pictures == 12 && sounds == 7 && editors == 6);
    for (s = 0; s < 7; s++) {
        assert(
            assoc_factory(sound_ext[s], app, (int)sizeof(app), icon, (int)sizeof(icon))
            == 1);
        assert(strcmp(app, "SOUND.APP") == 0);
        assert(strcmp(icon, sound_icon[s]) == 0);
    }
    assert(assoc_factory("log", app, (int)sizeof(app), icon, (int)sizeof(icon)) == 1);
    assert(strcmp(app, "EDITOR.APP") == 0 && strcmp(icon, "document") == 0);
    assert(assoc_factory("DOC", app, (int)sizeof(app), icon, (int)sizeof(icon)) == 1);
    assert(strcmp(icon, "document") == 0);
    assert(assoc_factory("png", app, (int)sizeof(app), icon, (int)sizeof(icon)) == 1);
    assert(strcmp(app, "PICTURE.APP") == 0 && strcmp(icon, "image") == 0);
    assert(assoc_factory("XYZ", app, (int)sizeof(app), NULL, 0) == 0);
    assert(strcmp(assoc_resident_name("EDITOR.APP"), "Text Editor") == 0);
    assert(strcmp(assoc_resident_name("PICTURE.APP"), "Picture Viewer") == 0);
    assert(strcmp(assoc_resident_name("SOUND.APP"), "Sound Player") == 0);
    assert(assoc_resident_name("CALC.APP") == NULL);
}

static void
test_ext(void)
{
    AssocDecision d;

    expect_ext("file.tar.gz", "GZ");
    expect_ext("README", "");
    expect_ext("a.", "");
    expect_ext(".bashrc", "BASHRC");
    expect_ext("C:/DIR.OLD/README", "");
    expect_ext("C:/A.B/C.TXT", "TXT");
    expect_ext("notes.log", "LOG");
    expect_ext("C:\\DIR\\SONG.mid", "MID");
    assoc_decide(NULL, 0, "XYZ", NULL, &d);
    assert(d.kind == ASSOC_TEXT && d.app[0] == '\0');
    assoc_decide(NULL, 0, "", "ARTVIEW.APP", &d);
    assert(d.kind == ASSOC_TEXT && d.app[0] == '\0');
    assoc_decide(NULL, 0, NULL, "ARTVIEW.APP", &d);
    assert(d.kind == ASSOC_TEXT);
}

static void
test_decide(void)
{
    AssocClaim rows[2];
    AssocDecision d;
    char saved[APP_ID_N], icon[APP_ICON_N];

    set_claim(&rows[0], "ARTVIEW.APP", "PNG", "sketch");
    set_claim(&rows[1], "PICTURE.APP", "PNG", "image");
    expect_open(rows, 2, "Photo.PNG", "VIEWER.APP", "VIEWER.APP", "");
    expect_open(NULL, 0, "data.BIN", "VIEWER.APP", "VIEWER.APP", "");
    expect_open(rows, 2, "Photo.PNG", NULL, "PICTURE.APP", "image");
    expect_open(rows, 2, "Photo.PNG", "", "PICTURE.APP", "image");
    set_claim(&rows[0], "PICTURE.APP", "PNG", "image");
    set_claim(&rows[1], "ARTVIEW.APP", "PNG", "sketch");
    expect_open(rows, 2, "Photo.PNG", NULL, "PICTURE.APP", "image");
    expect_open(rows, 2, "Photo.PNG", "ARTVIEW.APP", "ARTVIEW.APP", "sketch");

    set_claim(&rows[0], "ARTVIEW.APP", "PNG", "sketch");
    expect_open(rows, 1, "Photo.PNG", NULL, "ARTVIEW.APP", "sketch");

    set_claim(&rows[0], "ARTVIEW.APP", "PNG", "sketch");
    set_claim(&rows[1], "SKETCH.APP", "PNG", "file");
    assoc_decide(rows, 2, "PNG", NULL, &d);
    assert(d.kind == ASSOC_CHOOSE && d.app[0] == '\0' && d.icon[0] == '\0');
    assert(assoc_icon_of(rows, 2, "a.PNG", NULL, icon, (int)sizeof(icon)) == 0);
    set_claim(&rows[0], "SKETCH.APP", "PNG", "file");
    set_claim(&rows[1], "ARTVIEW.APP", "PNG", "sketch");
    assoc_decide(rows, 2, "PNG", "", &d);
    assert(d.kind == ASSOC_CHOOSE && d.app[0] == '\0');

    set_claim(&rows[0], "PICTURE.APP", "PNG", "image");
    set_claim(&rows[1], "ARTVIEW.APP", "PNG", "sketch");
    snprintf(saved, sizeof(saved), "PICTURE.APP");
    assoc_decide(rows, 2, "PNG", saved, &d);
    assert(d.kind == ASSOC_OPEN && strcmp(d.app, "PICTURE.APP") == 0);
    assert(strcmp(saved, "PICTURE.APP") == 0);
    snprintf(saved, sizeof(saved), "GONE.APP");
    assoc_decide(rows, 2, "PNG", saved, &d);
    assert(d.kind == ASSOC_MISSING);
    assert(strcmp(d.app, "GONE.APP") == 0 && d.icon[0] == '\0');
    assert(strcmp(saved, "GONE.APP") == 0);
    assert(assoc_icon_of(rows, 2, "a.PNG", saved, icon, (int)sizeof(icon)) == 0);

    set_claim(&rows[0], "PICTURE.APP", "JPG", "image");
    assoc_decide(rows, 1, "PNG", NULL, &d);
    assert(d.kind == ASSOC_NONE && d.app[0] == '\0');
    assert(assoc_icon_of(rows, 1, "a.PNG", NULL, icon, (int)sizeof(icon)) == 0);
}

static void
test_cache(void)
{
    static AssocClaim claims[APP_CLAIM_MAX];
    AssocDecision d;
    char exts[8][APP_EXT_N];
    char list[64], icon[APP_ICON_N];
    int n, i;

    n = assoc_parse_extension_list(" png, PNG ,jpg, *.GIF, TOOLONGEXT123, ?", exts, 8);
    assert(n == 2);
    assert(strcmp(exts[0], "PNG") == 0 && strcmp(exts[1], "JPG") == 0);
    assert(assoc_icon_name_ok("12") == 0);
    assert(assoc_icon_name_ok("123") == 0);
    assert(assoc_icon_name_ok("image") == 1);
    assert(assoc_icon_name_ok("sketch") == 1);
    assert(assoc_icon_name_ok("") == 0);
    assert(assoc_icon_name_ok(NULL) == 0);

    assoc_cache_reset();
    n = assoc_collect(claims, APP_CLAIM_MAX);
    assert(find_claim(claims, n, "PICTURE.APP", "PNG") >= 0);
    expect_open(claims, n, "Photo.PNG", NULL, "PICTURE.APP", "image");
    expect_open(claims, n, "notes.LOG", "", "EDITOR.APP", "document");
    expect_open(claims, n, "song.MID", NULL, "SOUND.APP", "midi");
    expect_open(claims, n, "clip.WAV", NULL, "SOUND.APP", "sound");

    assoc_cache_reset();
    assoc_parse_begin("ARTVIEW.APP");
    assoc_parse_extensions("PNG");
    assoc_parse_icon("PNG", "sketch");
    assoc_parse_commit();
    n = assoc_collect(claims, APP_CLAIM_MAX);
    expect_open(claims, n, "Photo.PNG", NULL, "PICTURE.APP", "image");

    assoc_cache_reset();
    assoc_parse_begin("PICTURE.APP");
    assoc_parse_extensions("PNG,JPG");
    assoc_parse_icon("PNG", "123");
    assoc_parse_icon("GIF", "image");
    assoc_parse_commit();
    assert(assoc_parse_dropped() == 0);
    n = assoc_collect(claims, APP_CLAIM_MAX);
    i = find_claim(claims, n, "PICTURE.APP", "PNG");
    assert(i >= 0 && claims[i].icon[0] == '\0');
    assert(find_claim(claims, n, "PICTURE.APP", "GIF") < 0);
    expect_open(claims, n, "a.PNG", NULL, "PICTURE.APP", "image");

    assoc_cache_reset();
    assoc_parse_begin("PICTURE.APP");
    assoc_parse_extensions("JPG");
    assoc_parse_commit();
    assoc_parse_begin("ARTVIEW.APP");
    assoc_parse_extensions("PNG");
    assoc_parse_icon("PNG", "sketch");
    assoc_parse_commit();
    n = assoc_collect(claims, APP_CLAIM_MAX);
    assert(find_claim(claims, n, "PICTURE.APP", "PNG") < 0);
    assert(find_claim(claims, n, "PICTURE.APP", "JPG") >= 0);
    expect_open(claims, n, "a.PNG", NULL, "ARTVIEW.APP", "sketch");
    expect_open(claims, n, "a.PNG", "ARTVIEW.APP", "ARTVIEW.APP", "sketch");

    assoc_parse_begin("SKETCH.APP");
    assoc_parse_extensions("PNG");
    assoc_parse_commit();
    n = assoc_collect(claims, APP_CLAIM_MAX);
    assoc_decide(claims, n, "PNG", NULL, &d);
    assert(d.kind == ASSOC_CHOOSE && d.app[0] == '\0');
    assert(assoc_icon_of(claims, n, "a.PNG", NULL, icon, (int)sizeof(icon)) == 0);

    assoc_cache_reset();
    assoc_parse_begin("PICTURE.APP");
    assoc_parse_extensions("JPG");
    assoc_parse_commit();
    n = assoc_collect(claims, APP_CLAIM_MAX);
    assoc_decide(claims, n, "PNG", NULL, &d);
    assert(d.kind == ASSOC_NONE);
    assert(assoc_icon_of(claims, n, "a.PNG", NULL, icon, (int)sizeof(icon)) == 0);

    letter_list(list, (int)sizeof(list), 17);
    assoc_cache_reset();
    assoc_parse_begin("ARTVIEW.APP");
    assoc_parse_extensions(list);
    assert(assoc_parse_dropped() == 1);
    assoc_parse_commit();
    assert(assoc_parse_dropped() == 1);
    n = assoc_collect(claims, APP_CLAIM_MAX);
    assert(count_app(claims, n, "ARTVIEW.APP") == 16);
    assert(find_claim(claims, n, "ARTVIEW.APP", "A") >= 0);
    assert(find_claim(claims, n, "ARTVIEW.APP", "P") >= 0);
    assert(find_claim(claims, n, "ARTVIEW.APP", "Q") < 0);
    assoc_parse_begin("ARTVIEW.APP");
    assert(assoc_parse_dropped() == 0);
}

static void
test_dos_claims(void)
{
    AssocClaim claims[APP_CLAIM_MAX];
    AssocDecision decision;
    int n;

    dos = 1;
    assoc_cache_reset();
    assoc_decide(NULL, 0, "BIN", "VIEWER.APP", &decision);
    assert(decision.kind == ASSOC_MISSING);
    assoc_parse_begin("VIEWER.APP");
    assoc_parse_commit();
    expect_open(NULL, 0, "data.BIN", "VIEWER.APP", "VIEWER.APP", "");
    assert(assoc_collect(claims, APP_CLAIM_MAX) == 0);

    assoc_parse_begin("ARTVIEW.APP");
    assoc_parse_extensions("PNG");
    assoc_parse_icon("PNG", "sketch");
    assoc_parse_commit();
    n = assoc_collect(claims, APP_CLAIM_MAX);
    expect_open(claims, n, "a.PNG", NULL, "ARTVIEW.APP", "sketch");
    assoc_decide(claims, n, "PNG", "PICTURE.APP", &decision);
    assert(decision.kind == ASSOC_MISSING);
    assoc_decide(claims, n, "WAV", NULL, &decision);
    assert(decision.kind == ASSOC_NONE);

    assoc_parse_begin("PICTURE.APP");
    assoc_parse_commit();
    n = assoc_collect(claims, APP_CLAIM_MAX);
    expect_open(claims, n, "a.PNG", NULL, "ARTVIEW.APP", "sketch");

    assoc_parse_begin("PICTURE.APP");
    assoc_parse_extensions("PNG");
    assoc_parse_commit();
    n = assoc_collect(claims, APP_CLAIM_MAX);
    expect_open(claims, n, "a.PNG", NULL, "PICTURE.APP", "image");
    expect_open(claims, n, "a.PNG", "PICTURE.APP", "PICTURE.APP", "image");
}

int
main(void)
{
    test_factory();
    test_ext();
    test_decide();
    test_cache();
    test_dos_claims();
    puts(
        "Associations: factory rows, two claimants, one-time choice, missing apps, and icons passed");
    return 0;
}
