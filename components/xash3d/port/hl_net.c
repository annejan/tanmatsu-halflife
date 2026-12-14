// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The engine's network code compiles against lwIP's headers, but the badge
// runs it with -noip -noip6 (main/main.c): single player goes through the
// engine's loopback and never opens a socket. These replace the lwIP
// functions that engine/common/net_ws.c and xrcon.c call, so lwIP itself
// (108K) stays out of the app. Each one fails as a socket call does when
// there is no network.

#include <errno.h>

#include "lwip/inet.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"

const struct in6_addr in6addr_any = {0};

static int no_network(void) {
    errno = ENETDOWN;
    return -1;
}

u32_t ipaddr_addr(const char* cp) {
    (void)cp;
    return IPADDR_NONE;
}

int lwip_socket(int domain, int type, int protocol) {
    (void)domain;
    (void)type;
    (void)protocol;
    return no_network();
}

int lwip_accept(int s, struct sockaddr* addr, socklen_t* addrlen) {
    (void)s;
    (void)addr;
    (void)addrlen;
    return no_network();
}

int lwip_bind(int s, const struct sockaddr* name, socklen_t namelen) {
    (void)s;
    (void)name;
    (void)namelen;
    return no_network();
}

int lwip_connect(int s, const struct sockaddr* name, socklen_t namelen) {
    (void)s;
    (void)name;
    (void)namelen;
    return no_network();
}

int lwip_listen(int s, int backlog) {
    (void)s;
    (void)backlog;
    return no_network();
}

int lwip_getsockname(int s, struct sockaddr* name, socklen_t* namelen) {
    (void)s;
    (void)name;
    (void)namelen;
    return no_network();
}

int lwip_getsockopt(int s, int level, int optname, void* optval, socklen_t* optlen) {
    (void)s;
    (void)level;
    (void)optname;
    (void)optval;
    (void)optlen;
    return no_network();
}

int lwip_setsockopt(int s, int level, int optname, const void* optval, socklen_t optlen) {
    (void)s;
    (void)level;
    (void)optname;
    (void)optval;
    (void)optlen;
    return no_network();
}

ssize_t lwip_recv(int s, void* mem, size_t len, int flags) {
    (void)s;
    (void)mem;
    (void)len;
    (void)flags;
    return no_network();
}

ssize_t lwip_recvfrom(int s, void* mem, size_t len, int flags, struct sockaddr* from, socklen_t* fromlen) {
    (void)s;
    (void)mem;
    (void)len;
    (void)flags;
    (void)from;
    (void)fromlen;
    return no_network();
}

ssize_t lwip_send(int s, const void* dataptr, size_t size, int flags) {
    (void)s;
    (void)dataptr;
    (void)size;
    (void)flags;
    return no_network();
}

ssize_t lwip_sendto(int s, const void* dataptr, size_t size, int flags, const struct sockaddr* to,
                    socklen_t tolen) {
    (void)s;
    (void)dataptr;
    (void)size;
    (void)flags;
    (void)to;
    (void)tolen;
    return no_network();
}

int lwip_getaddrinfo(const char* nodename, const char* servname, const struct addrinfo* hints,
                     struct addrinfo** res) {
    (void)nodename;
    (void)servname;
    (void)hints;
    if (res != NULL) {
        *res = NULL;
    }
    return EAI_FAIL;
}

void lwip_freeaddrinfo(struct addrinfo* ai) {
    (void)ai;
}
