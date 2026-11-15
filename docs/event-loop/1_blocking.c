// DEMO 1: BLOCKING I/O, single thread.
// accept() and recv() put the thread to sleep. While we sleep inside
// recv() for client A, nobody else can be served.
#include "common.h"

int main(int argc, char **argv) {
    int port = argc > 1 ? atoi(argv[1]) : 7001;
    int srv = make_listener(port);
    LOG("blocking server on :%d", port);

    while (1) {
        LOG("accept()  -> thread sleeps until a client connects");
        int c = accept(srv, NULL, NULL);
        LOG("client fd=%d connected", c);

        while (1) {
            char buf[1024];
            LOG("recv(fd=%d) -> thread sleeps until THIS client sends data", c);
            ssize_t r = recv(c, buf, sizeof buf, 0);
            if (r <= 0) break;
            LOG("fd=%d sent %zd bytes, replying +PONG", c, r);
            send(c, "+PONG\r\n", 7, 0);
        }
        close(c);
        LOG("fd=%d closed", c);
    }
}
