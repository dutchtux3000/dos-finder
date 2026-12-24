/* Silent Linux frontend for the shared decoder probe. */
#include <dirent.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "probe_api.h"
#include "probe_alloc.h"

static int
fd_count(void)
{
    DIR *dir;
    struct dirent *entry;
    int count;

    count = 0;
    dir = opendir("/proc/self/fd");
    if (dir == NULL) return -1;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] != '.') {
            ++count;
        }
    }
    closedir(dir);
    return count;
}

int
main(int argc, char **argv)
{
    VideoProbeResult p;
    int i, rc, failed, before_fds, after_fds;
    size_t peak, live;

    if (argc < 2) {
        fputs("usage: video_decode_probe FILE [FILE ...]\n", stderr);
        return 2;
    }
    failed = 0;
    for (i = 1; i < argc; ++i) {
        memset(&p, 0, sizeof(p));
        before_fds = fd_count();
        probe_reset_peak();
        rc = video_probe_api.decode(argv[i], &p);
        peak = probe_peak_bytes();
        live = probe_live_bytes();
        after_fds = fd_count();
        printf("{\"result\":%d,\"frames\":%d,\"width\":%d,\"height\":%d,"
               "\"pixel_format\":\"%s\",\"has_audio\":%d,\"first_hash\":%" PRIu32
               ",\"last_hash\":%" PRIu32 ",\"hash\":%" PRIu32
               ",\"first_pts\":%.6f,\"last_pts\":%.6f,\"monotonic\":%d,"
               "\"peak_bytes\":%zu,\"live_bytes\":%zu,\"fd_delta\":%d}\n",
               rc, p.frames, p.width, p.height, p.pixel_format, p.audio, p.first_hash,
               p.last_hash, p.hash, p.first_pts, p.last_pts, p.monotonic, peak, live,
               after_fds - before_fds);
        if (rc < 0 || live != 0 || before_fds < 0 || after_fds != before_fds) {
            failed = 1;
        }
    }
    return failed;
}
