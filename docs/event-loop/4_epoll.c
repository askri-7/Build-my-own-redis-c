// DEMO 4: EVENT LOOP with epoll (what Redis does on Linux).
// Like select(), one blocking call sleeps until something is ready. But
// epoll_wait() returns ONLY the ready fds, so there is no scanning of the
// idle ones. This single-threaded loop is the heart of Redis.
#include "common.h"
#include <sys/epoll.h>

int main(int argc, char **argv) {
    int port = argc > 1 ? atoi(argv[1]) : 7004;
    int srv = make_listener(port);
    LOG("epoll server on :%d", port);

    int ep = epoll_create1(0);
    struct epoll_event ev = { .events = EPOLLIN, .data.fd = srv };
    epoll_ctl(ep, EPOLL_CTL_ADD, srv, &ev);          // register interest once

    struct epoll_event events[64];
    while (1) {
        LOG("epoll_wait() -> thread sleeps until some registered fd is ready");
        int n = epoll_wait(ep, events, 64, -1);      // -1 = sleep forever
        LOG("epoll_wait() woke up: %d ready fd(s), handed over directly", n);

        for (int i = 0; i < n; i++) {                // only the READY ones
            int fd = events[i].data.fd;

            if (fd == srv) {
                int c = accept(srv, NULL, NULL);
                struct epoll_event cev = { .events = EPOLLIN, .data.fd = c };
                epoll_ctl(ep, EPOLL_CTL_ADD, c, &cev);
                LOG("accepted fd=%d", c);
            } else {
                char buf[1024];
                ssize_t r = recv(fd, buf, sizeof buf, 0);
                if (r <= 0) {
                    LOG("fd=%d closed", fd);
                    epoll_ctl(ep, EPOLL_CTL_DEL, fd, NULL);
                    close(fd);
                } else {
                    LOG("fd=%d sent %zd bytes, replying +PONG", fd, r);
                    send(fd, "+PONG\r\n", 7, 0);
                }
            }
        }
    }
}
