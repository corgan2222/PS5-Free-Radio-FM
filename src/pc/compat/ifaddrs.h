/* One entry: this PC's address on the network its route leads out of (src/pc/posix.c). */
#pragma once
struct ifaddrs { struct ifaddrs *ifa_next; const char *ifa_name; struct sockaddr *ifa_addr; };
int getifaddrs(struct ifaddrs **out);
void freeifaddrs(struct ifaddrs *p);
