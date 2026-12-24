#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "apps/help/markdown.h"
#include "apps/help/topics.h"

static const struct {
    int topic;
    const char *file;
} files[] = {{HELP_DESKTOP, "desktop"},
             {HELP_FOLDER, "folder"},
             {HELP_EDITOR, "editor"},
             {HELP_PICTURE, "picture"},
             {HELP_SOUND, "sound"},
             {HELP_CD, "cd"},
             {HELP_SEARCH, "search"},
             {HELP_CALC, "calc"},
             {HELP_SETTINGS, "settings"},
             {HELP_ABOUT, "about"},
             {HELP_LICENSE, "license"},
             {HELP_INFO, "info"},
             {HELP_OPEN, "open"},
             {HELP_SAVE, "save"},
             {HELP_PICKDIR, "pickdir"},
             {HELP_HELP, "help"},
             {HELP_MIXER, "mixer"},
             {HELP_FIRST_USE, "firstuse"},
             {HELP_TRASH, "trash"},
             {HELP_REDRAW, "redraw"},
             {HELP_PERF, "perf"},
             {HELP_MEM, "mem"},
             {HELP_CONNECTIONS, "connections"},
             {HELP_SHORTCUTS, "shortcuts"},
             {HELP_VIEWER, "viewer"},
             {HELP_KYUSHIKI, "kyushiki"},
             {HELP_POWER, "power"},
             {HELP_VIDEO, "video"}};

static char drawn[4096];
static int n, bolds, kinds[6], max_x, max_y;
static int link_chars, last_link, first_link, link_y;

static void
collect(void *ctx, int x, int y, char c, int bold, int kind, int link)
{
    (void)ctx;
    assert(n < (int)sizeof(drawn) - 1);
    drawn[n++] = c;
    drawn[n] = '\0';
    if (link >= 0) {
        link_chars++;
        if (first_link < 0) {
            first_link = link;
        }
        last_link = link;
        if (y > link_y) {
            link_y = y;
        }
    }
    bolds += bold != 0;
    kinds[kind]++;
    if (x > max_x) {
        max_x = x;
    }
    if (y > max_y) {
        max_y = y;
    }
}

static void
test_links(void)
{
    const char *s;
    char partial[256];
    size_t i;
    int height;
    s = "[**Text editor**](editor.md),[Folders](folder.md) [missing](no.md) [web](https://example.com)";
    n = bolds = link_chars = 0;
    first_link = last_link = -1;
    help_markdown_linked(s, 1000, collect, NULL, help_topic_link);
    assert(strstr(drawn, "Text editor,Folders") != NULL);
    assert(strstr(drawn, "editor.md") == NULL && strstr(drawn, "folder.md") == NULL);
    assert(strstr(drawn, "[missing](no.md)") != NULL);
    assert(strstr(drawn, "[web](https://example.com)") != NULL);
    assert(first_link == 0 && last_link > 0 && link_chars == 18 && bolds == 11);
    assert(help_markdown_target(s, first_link, help_topic_link) == HELP_EDITOR);
    assert(help_markdown_target(s, last_link, help_topic_link) == HELP_FOLDER);
    assert(help_markdown_target(s, -1, help_topic_link) == -1);
    assert(help_markdown_target(s, 10000, help_topic_link) == -1);
    assert(help_topic_link("../folder.md", 12) == -1);
    assert(help_topic_link("install.md", 10) == -1);
    n = link_y = max_x = 0;
    s = "[folder and file details](folder.md)";
    height = help_markdown_linked(s, 64, collect, NULL, help_topic_link);
    assert(max_x < 64 && link_y == 32 && height == 48);
    assert(strstr(drawn, "folder.md") == NULL);
    n = max_y = max_x = 0;
    help_markdown_linked("[12345678](folder.md).", 64, collect, NULL, help_topic_link);
    assert(strcmp(drawn, "12345678.") == 0 && max_y == 0 && max_x == 64);
    n = 0;
    s = "[unfinished]( [empty]() [] (folder.md)";
    help_markdown_linked(s, 1000, collect, NULL, help_topic_link);
    assert(strstr(drawn, "[unfinished](") && strstr(drawn, "[empty]()"));
    s = "**bold** [**label**](folder.md) [bad](unknown) [x](editor.md)";
    for (i = 0; i <= strlen(s); i++) {
        memcpy(partial, s, i);
        partial[i] = '\0';
        help_markdown_linked(partial, 24, NULL, NULL, help_topic_link);
    }
}

static void
test_table(void)
{
    const char *s;
    int height;

    s = "Intro\n| Shortcut | Action |\r\n| --- | --- |\r\n"
        "| Ctrl+Shift+Tab | [Open folder](folder.md) |\r\n## Next\n";
    n = max_x = link_y = kinds[4] = kinds[5] = 0;
    height = help_markdown_linked(s, 168, collect, NULL, help_topic_link);
    assert(strcmp(drawn, "IntroShortcutActionCtrl+Shift+TabOpen folderNext") == 0);
    assert(kinds[4] == 14 && kinds[5] == 25);
    assert(max_x < 160 && link_y == 57 && height == 98);
    assert(help_markdown_target(s, last_link, help_topic_link) == HELP_FOLDER);
    s = "| Shortcut | Action |\n| --- | --- |\n"
        "| Ctrl+Shift+Tab | Open folder |\n## Next\n";
    assert(help_markdown_section(s, 168, 0) == 66);
    n = 0;
    help_markdown("| Shortcut | Action |\n| no | divider |", 320, collect, NULL);
    assert(strcmp(drawn, "|Shortcut|Action||no|divider|") == 0);
}

static void
test_topic_order(void)
{
    static const int expected[] = {
        HELP_FIRST_USE, HELP_SHORTCUTS, HELP_DESKTOP,  HELP_TRASH,   HELP_CONNECTIONS,
        HELP_FOLDER,    HELP_OPEN,      HELP_PICKDIR,  HELP_SEARCH,  HELP_INFO,
        HELP_EDITOR,    HELP_VIEWER,    HELP_KYUSHIKI, HELP_SAVE,    HELP_PICTURE,
        HELP_SOUND,     HELP_VIDEO,     HELP_CD,       HELP_MIXER,   HELP_CALC,
        HELP_SETTINGS,  HELP_HELP,      HELP_ABOUT,    HELP_LICENSE, HELP_REDRAW,
        HELP_PERF,      HELP_MEM,       HELP_POWER};
    int row, topic, j;
    assert(sizeof(expected) / sizeof(expected[0]) == (size_t)help_topic_count());
    for (row = 0; row < help_topic_count(); row++) {
        topic = help_topic_at(row);
        assert(topic == expected[row]);
        assert(help_topic_row(topic) == row);
        for (j = 0; j < row; j++) {
            assert(help_topic_at(j) != topic);
        }
    }
    assert(help_topic_at(-1) == -1 && help_topic_at(help_topic_count()) == -1);
    assert(help_topic_row(HELP_INSTALL) == -1);
}

int
main(void)
{
    int i, height, j, links;
    size_t bytes;
    FILE *f;
    char path[512], raw[16384], message[128];
    const char *text, *bracket, *close;
    char *loaded;
    text = "# Title\n\n## Section\n- A **bold** word\n\nunknown _mark_ and [link]\n";
    height = help_markdown(text, 160, collect, NULL);
    assert(strstr(drawn, "TitleSection") != NULL);
    assert(strstr(drawn, "A boldword") == NULL);
    assert(strstr(drawn, "**") == NULL);
    assert(strstr(drawn, "_mark_") != NULL);
    assert(strstr(drawn, "[link]") != NULL);
    assert(kinds[1] == 5 && kinds[2] == 7 && kinds[3] > 0);
    assert(bolds == 16);
    assert(max_x < 160 && height > max_y);
    assert(help_markdown_section(text, 160, 0) == 46);
    n = bolds = max_x = max_y = 0;
    help_markdown("one two three", 56, collect, NULL);
    assert(max_x < 56 && max_y == 16);
    n = max_x = max_y = 0;
    help_markdown("unbrokenword", 24, collect, NULL);
    assert(max_x == 88 && max_y == 0);
    n = 0;
    help_markdown("**unclosed _x_ ###", 400, collect, NULL);
    assert(strcmp(drawn, "**unclosed_x_###") == 0);
    n = 0;
    help_markdown("**one** **two**", 400, collect, NULL);
    assert(strcmp(drawn, "onetwo") == 0);
    test_links();
    test_table();
    test_topic_order();
    assert(sizeof(files) / sizeof(files[0]) == (size_t)help_topic_count());
    for (i = 0; i < help_topic_count(); i++) {
        assert(files[i].topic == i);
        snprintf(path, sizeof(path), "%s/%s.md", HELP_ASSET_DIR, files[i].file);
        f = fopen(path, "rb");
        assert(f != NULL);
        bytes = fread(raw, 1, sizeof(raw) - 1, f);
        assert(!ferror(f) && feof(f));
        fclose(f);
        raw[bytes] = '\0';
        for (j = 0; j < (int)bytes; j++) {
            assert((unsigned char)raw[j] < 128);
        }
        loaded = help_topic_load(i, message, sizeof(message));
        assert(loaded != NULL);
        text = loaded;
        assert(strcmp(raw, text) == 0);
        for (j = 0; j < i; j++) {
            assert(strcmp(help_topic_label(i), help_topic_label(j)) != 0);
        }
        assert(text[0] == '#' && text[1] == ' ' && strlen(text) > 50);
        assert(help_topic_label(i)[0]);
        assert(help_markdown(text, 500, NULL, NULL) > 0);
        links = 0;
        for (bracket = strchr(text, '['); bracket != NULL;
             bracket = strchr(bracket + 1, '[')) {
            close = strchr(bracket + 1, ']');
            if (close != NULL && close[1] == '(') {
                assert(
                    help_markdown_target(text, (int)(bracket - text), help_topic_link)
                    >= 0);
                links++;
            }
        }
        assert(links > 0 || files[i].topic == HELP_POWER);
        free(loaded);
    }
    assert(help_topic_count() == HELP_INSTALL);
    puts("help renderer and ZIP topics: passed");
    return 0;
}
