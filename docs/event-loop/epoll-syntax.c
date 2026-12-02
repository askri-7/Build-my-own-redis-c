#include <sys/epoll.h>

// 1. Create the epoll instance (returns a file descriptor)
int epfd = epoll_create1(0);

// 2. Register a file descriptor you want to watch
struct epoll_event ev;
ev.events  = EPOLLIN;      // "tell me when there is data to read"
ev.data.fd = some_fd;      // remember which fd this is
epoll_ctl(epfd, EPOLL_CTL_ADD, some_fd, &ev);

// 3. Wait for events
struct epoll_event events[MAX_EVENT];
int n = epoll_wait(epfd, events, MAX_EVENT, -1);   // -1 = wait forever

// 4. Handle each ready fd
for (int i = 0; i < n; i++) {
    int fd = events[i].data.fd;
    // read/accept/etc.
}