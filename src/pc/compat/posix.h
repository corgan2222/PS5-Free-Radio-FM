/* Goes in front of every shared source on the PC (gcc -include): the POSIX file and socket calls they use, on Windows
 * (src/pc/posix.c). Three things differ from the C library's own versions:
 *   - names are UTF-8, and the PS5's folders lead to the PC's: see pc_path;
 *   - files are always binary, and rename replaces an existing file;
 *   - sockets are ints, errno is set by recv, timeouts are given as struct timeval. */
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <direct.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

/* Where the PS5's paths are on this PC. Set before anything else runs; both UTF-8. */
void pc_folders(const char *data, const char *music);

FILE *pc_fopen(const char *path, const char *mode);
int pc_stat(const char *path, struct stat *st);
int pc_rename(const char *from, const char *to);
int pc_remove(const char *path);
int pc_mkdir(const char *path);
int pc_access(const char *path);
#define fopen(p, m) pc_fopen(p, m)
#define stat(p, s) pc_stat(p, s)
#define rename(a, b) pc_rename(a, b)
#define remove(p) pc_remove(p)
#define unlink(p) pc_remove(p)
#define mkdir(p, mode) pc_mkdir(p)
#define access(p, mode) pc_access(p)
static inline int pc_chmod(const char *path) { (void)path; return 0; }
#define chmod(p, mode) pc_chmod(p)
#undef F_OK
#undef R_OK
#define F_OK 0
#define R_OK 4

struct pc_dirent { char d_name[1024]; };
typedef struct pc_dir pc_dir;
pc_dir *pc_opendir(const char *path);
struct pc_dirent *pc_readdir(pc_dir *d);
int pc_closedir(pc_dir *d);
#define DIR pc_dir
#define dirent pc_dirent
#define opendir(p) pc_opendir(p)
#define readdir(d) pc_readdir(d)
#define closedir(d) pc_closedir(d)

struct pc_pollfd { int fd; short events, revents; };
typedef unsigned nfds_t;
int pc_socket(int family, int type, int protocol);
int pc_poll(struct pc_pollfd *p, nfds_t n, int ms);
ssize_t pc_recvfrom(int s, void *buf, size_t n, int flags, struct sockaddr *from, socklen_t *len);
ssize_t pc_sendto(int s, const void *buf, size_t n, const struct sockaddr *to, socklen_t len);
int pc_setsockopt(int s, int level, int name, const void *value, socklen_t len);
int pc_getsockopt(int s, int level, int name, void *value, socklen_t *len);
int pc_fcntl(int s, int cmd, int flags);
#define pollfd pc_pollfd
#undef poll
#define poll(p, n, ms) pc_poll(p, n, ms)
#define socket(f, t, p) pc_socket(f, t, p)
#define recv(s, b, n, f) pc_recvfrom(s, b, n, f, NULL, NULL)
#define recvfrom(s, b, n, f, a, l) pc_recvfrom(s, b, n, f, a, l)
#define send(s, b, n, f) pc_sendto(s, b, n, NULL, 0)
#define sendto(s, b, n, f, a, l) pc_sendto(s, b, n, a, l)
#define setsockopt(s, l, o, v, n) pc_setsockopt(s, l, o, v, n)
#define getsockopt(s, l, o, v, n) pc_getsockopt(s, l, o, v, n)
#define close(s) closesocket((SOCKET)(s))
/* The loader puts a new build in while the game runs: this copy's threads must end then. 1: the plugin is switched off. */
extern volatile int pc_off;
/* Seconds long rests are the background threads' only: such a thread ends here once the plugin is off. */
unsigned pc_sleep(unsigned seconds);
#define sleep(s) pc_sleep(s)
#define listen(s, n) listen(s, SOMAXCONN)   /* a full queue refuses the browser here, where the PS5 lets it wait */
#define fcntl(s, c, f) pc_fcntl(s, c, f)
#define MSG_DONTWAIT 0x40000000
#define F_GETFL 1
#define F_SETFL 2
#define O_NONBLOCK 0x4000
#define SHUT_WR SD_SEND
#define SIGPIPE 13                      /* never raised here */
