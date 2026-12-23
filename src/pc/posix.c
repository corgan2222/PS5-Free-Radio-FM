// The POSIX calls of the shared sources on Windows: see compat/posix.h.
#include "../player/radio_version.h"
#include <ifaddrs.h>
#undef fopen
#undef stat
#undef rename
#undef remove
#undef poll
#undef socket
#undef recvfrom
#undef sendto
#undef setsockopt
#undef getsockopt
#undef dirent

volatile int pc_off;
unsigned pc_sleep(unsigned seconds) {
    for (unsigned i = 0; i < seconds * 10 && !pc_off; i++) Sleep(100);
    if (pc_off) pthread_exit(NULL);
    return 0;
}

#define PATH_MAX_W 1100
static wchar_t g_data[PATH_MAX_W], g_music[PATH_MAX_W];

static int wide(const char *t, wchar_t *out, int cap) { return MultiByteToWideChar(CP_UTF8, 0, t, -1, out, cap) > 0; }
void pc_folders(const char *data, const char *music) {
    wide(data, g_data, PATH_MAX_W);
    wide(music, g_music, PATH_MAX_W);
}

/* What follows folder `dir` in `path`, NULL when the path does not lie in it. */
static const char *below(const char *path, const char *dir) {
    size_t n = strlen(dir);
    return !strncmp(path, dir, n) && (!path[n] || path[n] == '/') ? path + n : NULL;
}
/* The n-th removable drive as "E:". 0 when there are fewer. */
static int usb_drive(int n, wchar_t *out) {
    DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; i++) {
        wchar_t root[] = { (wchar_t)(L'A' + i), L':', L'\\', 0 };
        if (!(drives >> i & 1) || GetDriveTypeW(root) != DRIVE_REMOVABLE || n--) continue;
        root[2] = 0;
        wcscpy(out, root);
        return 1;
    }
    return 0;
}
/* A path of the shared sources as Windows takes it. The PS5's folders: RADIO_DATA/music, RADIO_DATA, /mnt/usbN (the
   removable drives), /tmp. Any other path from the root is not there. */
static int pc_path(const char *path, wchar_t out[PATH_MAX_W]) {
    wchar_t head[PATH_MAX_W] = L"", rest[PATH_MAX_W];
    const char *r;
    if ((r = below(path, RADIO_DATA "/music"))) wcscpy(head, g_music);
    else if ((r = below(path, RADIO_DATA))) wcscpy(head, g_data);
    else if ((r = below(path, "/tmp"))) { DWORD n = GetTempPathW(PATH_MAX_W, head); if (n) head[n - 1] = 0; }
    else if (!strncmp(path, "/mnt/usb", 8) && path[8] >= '0' && path[8] <= '7' && (!path[9] || path[9] == '/')) {
        r = path + 9;
        if (!usb_drive(path[8] - '0', head)) { errno = ENOENT; return 0; }
    } else if (path[0] == '/') { errno = ENOENT; return 0; }
    else r = path;
    if (!wide(r, rest, PATH_MAX_W)) { errno = ENOENT; return 0; }
    const wchar_t *first = head[0] ? head : rest;
    int n = _snwprintf(out, PATH_MAX_W, L"%ls%ls%ls", first[0] && first[1] == L':' ? L"\\\\?\\" : L"", head, rest);   /* no limit of 260 signs */
    if (n < 0 || n >= PATH_MAX_W) { errno = ENAMETOOLONG; return 0; }
    for (wchar_t *c = out; *c; c++) if (*c == L'/') *c = L'\\';
    SetThreadErrorMode(SEM_FAILCRITICALERRORS, NULL);        /* an empty card reader: no window, just an error */
    return 1;
}

FILE *pc_fopen(const char *path, const char *mode) {
    wchar_t p[PATH_MAX_W], m[8];
    if (!pc_path(path, p)) return NULL;
    _snwprintf(m, 8, L"%hs%hs", mode, strchr(mode, 'b') ? "" : "b");
    return _wfopen(p, m);
}
int pc_stat(const char *path, struct stat *st) {
    wchar_t p[PATH_MAX_W];
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!pc_path(path, p)) return -1;
    if (!GetFileAttributesExW(p, GetFileExInfoStandard, &a)) { errno = ENOENT; return -1; }
    memset(st, 0, sizeof *st);
    st->st_mode = a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? S_IFDIR | 0755 : S_IFREG | 0644;
    st->st_size = a.nFileSizeHigh || a.nFileSizeLow > 0x7FFFFFFF ? 0x7FFFFFFF : (_off_t)a.nFileSizeLow;
    st->st_mtime = (time_t)((((uint64_t)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime) - 116444736000000000ull) / 10000000);
    return 0;
}
/* Replaces `to`. Another thread that has it open for a moment refuses that on Windows: again, for half a second. */
int pc_rename(const char *from, const char *to) {
    wchar_t a[PATH_MAX_W], b[PATH_MAX_W];
    if (!pc_path(from, a) || !pc_path(to, b)) return -1;
    for (int i = 0; i < 50; i++) {
        if (MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING)) return 0;
        DWORD e = GetLastError();
        if (e != ERROR_ACCESS_DENIED && e != ERROR_SHARING_VIOLATION) break;
        Sleep(10);
    }
    errno = EACCES;
    return -1;
}
int pc_remove(const char *path) { wchar_t p[PATH_MAX_W]; return pc_path(path, p) ? _wremove(p) : -1; }
int pc_mkdir(const char *path) { wchar_t p[PATH_MAX_W]; return pc_path(path, p) ? _wmkdir(p) : -1; }
int pc_access(const char *path) { wchar_t p[PATH_MAX_W]; return pc_path(path, p) ? _waccess(p, 0) : -1; }

struct pc_dir { _WDIR *d; struct pc_dirent e; };
pc_dir *pc_opendir(const char *path) {
    wchar_t p[PATH_MAX_W];
    pc_dir *d = pc_path(path, p) ? malloc(sizeof *d) : NULL;
    if (d && !(d->d = _wopendir(p))) { free(d); d = NULL; }
    return d;
}
struct pc_dirent *pc_readdir(pc_dir *d) {
    for (struct _wdirent *w; (w = _wreaddir(d->d));)
        if (WideCharToMultiByte(CP_UTF8, 0, w->d_name, -1, d->e.d_name, sizeof d->e.d_name, NULL, NULL) > 0) return &d->e;
    return NULL;
}
int pc_closedir(pc_dir *d) { _wclosedir(d->d); free(d); return 0; }

// ---------------- sockets ----------------
static void net_start(void) { WSADATA d; WSAStartup(MAKEWORD(2, 2), &d); }
int pc_socket(int family, int type, int protocol) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, net_start);
    SOCKET s = socket(family, type, protocol);
    if (s == INVALID_SOCKET) return -1;
    SetHandleInformation((HANDLE)s, HANDLE_FLAG_INHERIT, 0);
    return (int)s;                               /* handles fit an int, Windows guarantees it */
}
int pc_poll(struct pc_pollfd *p, nfds_t n, int ms) {
    WSAPOLLFD w[64];
    nfds_t at[64], k = 0;
    for (nfds_t i = 0; i < n; i++) {
        p[i].revents = 0;
        if (p[i].fd < 0 || k == 64) continue;    /* the shared sources never ask for more than 64 */
        w[k] = (WSAPOLLFD){ (SOCKET)p[i].fd, p[i].events, 0 };
        at[k++] = i;
    }
    if (!k) { Sleep((DWORD)ms); return 0; }
    int r = WSAPoll(w, k, ms);
    for (nfds_t i = 0; i < k; i++) p[at[i]].revents = w[i].revents;
    return r;
}
static int net_errno(void) {
    int e = WSAGetLastError();
    return e == WSAEWOULDBLOCK || e == WSAETIMEDOUT ? EAGAIN : e == WSAEINTR ? EINTR : ECONNRESET;
}
ssize_t pc_recvfrom(int s, void *buf, size_t n, int flags, struct sockaddr *from, socklen_t *len) {
    if (flags & MSG_DONTWAIT) {
        struct pc_pollfd p = { s, POLLIN, 0 };
        if (pc_poll(&p, 1, 0) <= 0) { errno = EAGAIN; return -1; }
    }
    int r = recvfrom((SOCKET)s, buf, (int)n, flags & ~MSG_DONTWAIT, from, len);
    if (r < 0) errno = net_errno();
    return r;
}
ssize_t pc_sendto(int s, const void *buf, size_t n, const struct sockaddr *to, socklen_t len) {
    int r = sendto((SOCKET)s, buf, (int)n, 0, to, len);
    if (r < 0) errno = net_errno();
    return r;
}
int pc_setsockopt(int s, int level, int name, const void *value, socklen_t len) {
    if (level == SOL_SOCKET && (name == SO_RCVTIMEO || name == SO_SNDTIMEO)) {
        const struct timeval *t = value;
        DWORD ms = (DWORD)(t->tv_sec * 1000 + t->tv_usec / 1000);
        return setsockopt((SOCKET)s, level, name, (const char *)&ms, sizeof ms);
    }
    if (level == SOL_SOCKET && name == SO_REUSEADDR) return 0;   /* on Windows: two programs on one port. A port just closed is free anyway */
    return setsockopt((SOCKET)s, level, name, value, len);
}
int pc_getsockopt(int s, int level, int name, void *value, socklen_t *len) { return getsockopt((SOCKET)s, level, name, value, len); }
int pc_fcntl(int s, int cmd, int flags) {
    u_long on = (flags & O_NONBLOCK) != 0;
    return cmd == F_SETFL ? ioctlsocket((SOCKET)s, FIONBIO, &on) : 0;
}

int getifaddrs(struct ifaddrs **out) {
    static __thread struct ifaddrs one;          /* used and freed at once (web.c) */
    static __thread struct sockaddr_in me;
    struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons(53) };
    socklen_t len = sizeof me;
    to.sin_addr.s_addr = htonl(0x08080808);      /* no packet leaves: the route tells the own address */
    int s = pc_socket(AF_INET, SOCK_DGRAM, 0);
    int ok = s >= 0 && !connect((SOCKET)s, (struct sockaddr *)&to, sizeof to) && !getsockname((SOCKET)s, (struct sockaddr *)&me, &len);
    if (s >= 0) closesocket((SOCKET)s);
    one = (struct ifaddrs){ NULL, "net", (struct sockaddr *)&me };
    *out = ok ? &one : NULL;
    return 0;
}
void freeifaddrs(struct ifaddrs *p) { (void)p; }

// ---------------- for libsmb2 ----------------
/* rand_s is the system's own generator: nothing to seed. The numbers go into the sign-in and the encryption. */
void srandom(unsigned seed) { (void)seed; }
int random(void) { unsigned v = 0; rand_s(&v); return (int)(v & 0x7FFFFFFF); }
int getlogin_r(char *buf, size_t size) { (void)buf; (void)size; return ENXIO; }     /* netfs.c gives the user itself */
