#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "apps/help/markdown.h"
#include "apps/help/topics.h"

int
main(void)
{
    const char *s;
    int i, y, prev;
    s = help_topic_text(HELP_INSTALL);
    assert(help_topic_count() == 1);
    assert(help_topic_at(0) == HELP_INSTALL && help_topic_row(HELP_INSTALL) == 0);
    assert(help_topic_at(1) == -1 && help_topic_row(HELP_FIRST_USE) == -1);
    assert(s[0] == '#');
    assert(strstr(s, "## License\n") && strstr(s, "## Location\n"));
    assert(strstr(s, "## Finished\n"));
    prev = -1;
    for (i = 0; i < 3; i++) {
        y = help_markdown_section(s, 500, i);
        assert(y > prev);
        prev = y;
    }
    puts("Installer help: embedded topic and page sections passed");
    return 0;
}
