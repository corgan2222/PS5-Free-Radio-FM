// The logs of earlier starts (logs.h): the names, which old ones go, and a rotation in a folder.
#include <assert.h>
#include <fcntl.h>
#include "logs.h"

static int has(const char *path) { return !access(path, F_OK); }

int main(int argc, char **argv) {
    char n[96];
    setenv("TZ", "UTC", 1);
    tzset();
    log_name(n, sizeof n, "player", 1796950861, 1);                      /* 2026-12-11 01:01:01 UTC */
    assert(!strcmp(n, "player_2026.12.11_01_01_01.log"));
    log_name(n, sizeof n, "menu", 0, 3);                                 /* a clock that is not set: the counter */
    assert(!strcmp(n, "menu_1970.01.01_00_00_00_3.log"));

    /* thirteen player logs, two menu logs and other files: the three oldest player logs go */
    char *names[20];
    int k = 0, drop[20];
    for (int i = 13; i >= 1; i--) { char s[64]; snprintf(s, sizeof s, "player_2026.12.%02d_10_00_00.log", i); names[k++] = strdup(s); }
    names[k++] = strdup("menu_2026.12.01_10_00_00.log");
    names[k++] = strdup("menu_2026.12.02_10_00_00.log");
    names[k++] = strdup("player_notes.txt");
    names[k++] = strdup("player.log");
    int d = log_old(names, k, "player", LOG_KEEP, drop);
    assert(d == 3);
    assert(!strcmp(names[drop[0]], "player_2026.12.01_10_00_00.log") && !strcmp(names[drop[2]], "player_2026.12.03_10_00_00.log"));
    assert(log_old(names, k, "menu", LOG_KEEP, drop) == 0);
    for (int i = 0; i < k; i++) free(names[i]);

    /* in a folder: the live log moves into logs/, a second start of the same second gets "_2", eleven become ten */
    assert(argc == 2);
    char path[512], logs[512];
    snprintf(logs, sizeof logs, "%s/logs", argv[1]);
    for (int run = 0; run < 12; run++) {
        snprintf(path, sizeof path, "%s/player.log", argv[1]);
        FILE *f = fopen(path, "w");
        assert(f);
        fprintf(f, "run %d\n", run);
        fclose(f);
        struct timespec ts[2] = { { 1796950861 + run / 2, 0 }, { 1796950861 + run / 2, 0 } };   /* two runs a second */
        utimensat(AT_FDCWD, path, ts, 0);
        log_rotate(argv[1], "player");
        assert(!has(path));
    }
    snprintf(path, sizeof path, "%s/player_2026.12.11_01_01_06_2.log", logs);
    assert(has(path));                                                    /* the newest: run 11 */
    snprintf(path, sizeof path, "%s/player_2026.12.11_01_01_01.log", logs);
    assert(!has(path));                                                   /* the two oldest went */
    int count = 0;
    DIR *dir = opendir(logs);
    for (struct dirent *e; (e = readdir(dir));) count += e->d_name[0] != '.';
    closedir(dir);
    assert(count == LOG_KEEP);
    puts("ok: log names, the newest ten kept");
    return 0;
}
