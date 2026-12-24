#include <errno.h>
#include <string.h>
#include "shell/first_use.h"
#include "shell/prefs.h"
#include "apps/help/window.h"
#include "platform/plat.h"

void
first_use_show(void)
{
    UiState *ui;
    unsigned long started;
    int slot, result, error, i;

    if (prefs_first_help_seen()) return;
    started = plat_msec();
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || ui->windows[i].context_tag == HELP_HELP) break;
    }
    if (i == UI_MAX_WINDOWS) {
        plat_log_step(started, "first use help: window=-1, no free window slot");
        return;
    }
    slot = help_show(HELP_FIRST_USE, -1);
    if (slot < 0) {
        plat_log_step(started, "first use help: window=-1, not marked as shown");
        return;
    }
    errno = 0;
    result = prefs_mark_first_help_seen();
    error = result != 0 ? errno : 0;
    plat_log_step(started, "first use help: window=%d save FINDER.INI=%d error=%d (%s)",
                  slot, result, error, error != 0 ? strerror(error) : "none");
}
