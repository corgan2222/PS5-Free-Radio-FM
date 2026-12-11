// The logs of earlier starts, for both payloads: at start the last run's <data>/<kind>.log moves to
// <data>/logs/<kind>_YYYY.MM.DD_HH_MM_SS.log, named after the time it was last written (the PS5's local time), and
// only the newest LOG_KEEP of each kind stay. <kind>.log itself stays the live log of the current run.
#pragma once
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define LOG_KEEP 10

/* "<kind>_YYYY.MM.DD_HH_MM_SS.log" for time t; n > 1 adds "_<n>", so that two logs of one second (or of a PS5 whose
   clock is not set) never share a name. */
static void log_name(char *out, size_t cap, const char *kind, time_t t, int n) {
    struct tm tm;
    localtime_r(&t, &tm);
    int k = snprintf(out, cap, "%s_%04d.%02d.%02d_%02d_%02d_%02d", kind, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
                     tm.tm_min, tm.tm_sec);
    if (k > 0 && (size_t)k < cap) snprintf(out + k, cap - (size_t)k, n > 1 ? "_%d.log" : ".log", n);
}

static int log_cmp(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
/* Of names[0..n), the logs of `kind` beyond the newest `keep`: their indexes in drop[], oldest first. The names'
   time stamps sort as text. Other files are left alone. Sorts names. Returns how many to drop. */
static int log_old(char **names, int n, const char *kind, int keep, int *drop) {
    size_t kl = strlen(kind);
    int mine = 0, out = 0;
    qsort(names, (size_t)n, sizeof *names, log_cmp);
    for (int i = 0; i < n; i++) {
        size_t l = strlen(names[i]);
        if (!strncmp(names[i], kind, kl) && names[i][kl] == '_' && l > kl + 4 && !strcmp(names[i] + l - 4, ".log")) mine++;
    }
    for (int i = 0; i < n && mine > keep; i++) {
        size_t l = strlen(names[i]);
        if (strncmp(names[i], kind, kl) || names[i][kl] != '_' || l <= kl + 4 || strcmp(names[i] + l - 4, ".log")) continue;
        drop[out++] = i;
        mine--;
    }
    return out;
}

/* The last run's <data>/<kind>.log into <data>/logs/, then the older ones of that kind away. */
static void log_rotate(const char *data, const char *kind) {
    char cur[256], dir[256], name[96], to[400];
    struct stat st;
    snprintf(cur, sizeof cur, "%s/%s.log", data, kind);
    snprintf(dir, sizeof dir, "%s/logs", data);
    mkdir(dir, 0755);
    if (!stat(cur, &st)) {
        for (int n = 1; n < 1000; n++) {
            log_name(name, sizeof name, kind, st.st_mtime, n);
            snprintf(to, sizeof to, "%s/%s", dir, name);
            if (access(to, F_OK)) break;
        }
        rename(cur, to);
    }
    char *names[256];
    int n = 0, drop[256];
    DIR *d = opendir(dir);
    for (struct dirent *e; d && n < 256 && (e = readdir(d));)
        if (e->d_name[0] != '.' && (names[n] = strdup(e->d_name))) n++;
    if (d) closedir(d);
    int k = log_old(names, n, kind, LOG_KEEP, drop);
    for (int i = 0; i < k; i++) { snprintf(to, sizeof to, "%s/%s", dir, names[drop[i]]); remove(to); }
    for (int i = 0; i < n; i++) free(names[i]);
}
