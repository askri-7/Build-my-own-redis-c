// DEMO 3: I/O MULTIPLEXING with select().
// ONE blocking call watches MANY fds. The thread sleeps inside select()
// (0% CPU) and wakes when at least one fd is ready. But select() only
// says HOW MANY are ready, so we scan every fd to find which ones.
#include "common.h"
#include <sys/select.h>

int main(int argc, char **argv) {
    int port = argc > 1 ? atoi(argv[1]) : 7003;
    int srv = make_listener(port);
    LOG("select() server on :%d", port);

    fd_set master;
    FD_ZERO(&master);
    FD_SET(srv, &master);
    int maxfd = srv;

    while (1) {
        fd_set rd = master;                 // select() overwrites the set, so pass a copy
        LOG("select() -> thread sleeps, watching fds 0..%d", maxfd);
        int ready = select(maxfd + 1, &rd, NULL, NULL, NULL);   // NULL timeout = sleep forever
        if (ready < 0) { perror("select"); break; }
        LOG("select() woke up: %d fd ready, scanning %d fds to find them", ready, maxfd + 1);

        for (int fd = 0; fd <= maxfd; fd++) {
            if (!FD_ISSET(fd, &rd)) continue;

            if (fd == srv) {
                int c = accept(srv, NULL, NULL);
                if (c >= FD_SETSIZE) { close(c); continue; }   // select() limit: 1024 fds
                FD_SET(c, &master);
                if (c > maxfd) maxfd = c;
                LOG("accepted fd=%d", c);
            } else {
                char buf[1024];
                ssize_t r = recv(fd, buf, sizeof buf, 0);
                if (r <= 0) {
                    LOG("fd=%d closed", fd);
                    close(fd);
                    FD_CLR(fd, &master);
                } else {
                    LOG("fd=%d sent %zd bytes, replying +PONG", fd, r);
                    send(fd, "+PONG\r\n", 7, 0);
                }
            }
        }
    }
}
