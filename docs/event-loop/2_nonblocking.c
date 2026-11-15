// DEMO 2: NON-BLOCKING I/O with polling (busy-wait).
// Sockets have O_NONBLOCK, so accept()/recv() never sleep: they return
// -1 with errno=EAGAIN when there is nothing to do. We just ask again and
// again, forever. Everyone is served, but the CPU is burned.
#include "common.h"
#include <fcntl.h>

static void set_nonblock(int fd) {
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
}

int main(int argc, char **argv) {
    int port = argc > 1 ? atoi(argv[1]) : 7002;
    int srv = make_listener(port);
    set_nonblock(srv);

    int clients[64], n = 0;
    long spins = 0;
    double last = now();
    clock_t cpu_last = clock();
    LOG("non-blocking server on :%d (this loop NEVER sleeps)", port);

    while (1) {
        spins++;

        int c = accept(srv, NULL, NULL);
        if (c >= 0 && n < 64) {
            set_nonblock(c);
            clients[n++] = c;
            LOG("accepted fd=%d", c);
        } else if (c < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
            perror("accept");
            break;
        }

        for (int i = 0; i < n; i++) {
            char buf[1024];
            ssize_t r = recv(clients[i], buf, sizeof buf, 0);
            if (r > 0) {
                LOG("fd=%d sent %zd bytes, replying +PONG", clients[i], r);
                send(clients[i], "+PONG\r\n", 7, 0);
            } else if (r == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) {
                LOG("fd=%d closed", clients[i]);
                close(clients[i]);
                clients[i--] = clients[--n];
            }
            // else: EAGAIN = "nothing yet", try again next spin
        }

        double t = now();
        if (t - last >= 1.0) {
            double cpu = (double)(clock() - cpu_last) / CLOCKS_PER_SEC / (t - last) * 100;
            LOG("stats: %ld loop iterations in the last second, CPU use %.0f%%", spins, cpu);
            spins = 0;
            last = t;
            cpu_last = clock();
        }
    }
}
