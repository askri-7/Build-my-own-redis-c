// Shared helpers for the I/O model demos.
#ifndef COMMON_H
#define COMMON_H

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>

// seconds since the first call (so logs start at 0.000s)
static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    static double t0 = -1;
    double t = ts.tv_sec + ts.tv_nsec / 1e9;
    if (t0 < 0) t0 = t;
    return t - t0;
}

#define LOG(...) do { printf("[%6.3fs] ", now()); printf(__VA_ARGS__); printf("\n"); } while (0)

// create a TCP socket listening on `port` (all interfaces)
static int make_listener(int port) {
    setbuf(stdout, NULL);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { perror("socket"); exit(1); }
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a = { .sin_family = AF_INET,
                             .sin_port = htons(port),
                             .sin_addr = { htonl(INADDR_ANY) } };
    if (bind(fd, (struct sockaddr *)&a, sizeof a) != 0) { perror("bind"); exit(1); }
    if (listen(fd, SOMAXCONN) != 0) { perror("listen"); exit(1); }
    return fd;
}

#endif
