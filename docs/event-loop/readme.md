# How Redis handles many clients: blocking, non-blocking, select, epoll

Each concept below has a small C program you can run. All four servers do the same job (reply `+PONG` to anything), and `test_clients.py` runs the same experiment on each:

> Client **A** connects and stays **idle**. Client **B** connects afterwards and sends `PING`.
> Can the server answer B while A is idle?

```bash
./run_demo.sh              # runs all four
./run_demo.sh 3_select     # runs one
```

## Results at a glance

| Server | B answered while A idle? | CPU while idle | How it waits |
|---|---|---|---|
| `1_blocking.c` | **No** (stuck until A closed, 2 s) | ~0% | sleeps inside `recv()` for ONE client |
| `2_nonblocking.c` | Yes (0.00 s) | **~99%** (443,347 loops/s) | never sleeps, keeps asking |
| `3_select.c` | Yes (0.00 s) | ~0% | sleeps in `select()`, scans all fds |
| `4_epoll.c` | Yes (0.00 s) | ~0% | sleeps in `epoll_wait()`, gets only ready fds |

These numbers come from a real run of the programs.

---

## 0. What does "blocked" mean?

When your thread calls a function like `recv()` and no data has arrived, the kernel **puts the thread to sleep**. It is removed from the CPU run queue and uses no CPU. When data arrives, the kernel wakes it up.

So "blocked" does **not** mean "burning CPU". It means "this thread can do nothing else until this one call returns". That is the whole problem: a sleeping thread cannot serve anyone else.

---

## 1. Blocking I/O (`1_blocking.c`)

```
main thread:  accept() -> recv(A) ............ sleeping ............ (B waits in the backlog queue)
```

The core of the program:

```c
int c = accept(srv, NULL, NULL);      // sleeps until someone connects
while (1) {
    ssize_t r = recv(c, buf, sizeof buf, 0);   // sleeps until THIS client sends
    if (r <= 0) break;
    send(c, "+PONG\r\n", 7, 0);
}
```

**What the demo shows** (real server log):

```
[ 0.394s] client fd=4 connected            <- A
[ 0.394s] recv(fd=4) -> thread sleeps until THIS client sends data
                                            <- B connected at ~0.7s, but nobody serves it
[ 2.698s] fd=4 closed                      <- A leaves
[ 2.698s] client fd=4 connected            <- only now is B accepted
[ 2.698s] fd=4 sent 6 bytes, replying +PONG
```

B waited **2 seconds** only because A was idle. If A had stayed connected forever, B would wait forever.

**The classic fix is one thread per client** (your `pthread` version). Each thread can sleep on its own client. This works, but costs:

- **Memory**: each thread has its own stack (often 8 MB of address space; real use is smaller).
- **Context switching**: the OS keeps switching between thousands of threads.
- **Locks**: threads share data, so you need mutexes.

For 10,000 mostly-idle connections, you pay for 10,000 sleeping threads that do almost nothing.

---

## 2. Non-blocking I/O (`2_nonblocking.c`)

Idea: tell the kernel "never put me to sleep on this socket".

```c
fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
```

Now `accept()` and `recv()` return immediately. If there is nothing, they return `-1` with `errno == EAGAIN` ("try again later"), which is **not an error**, only "no data yet".

```c
while (1) {                                   // never sleeps
    int c = accept(srv, NULL, NULL);          // -1/EAGAIN if nobody is connecting
    ...
    for (each client) {
        r = recv(client, buf, sizeof buf, 0); // -1/EAGAIN if nothing arrived
        ...
    }
}
```

One thread now serves every client, and B is answered instantly:

```
client B: got b'+PONG\r\n' after 0.00s   <-- served while A idle
```

**But look at the cost** (printed by the server itself):

```
[ 1.000s] stats: 443347 loop iterations in the last second, CPU use 99%
```

The thread asks "anything yet?" about 443,000 times per second and the answer is almost always "no". This is **busy-waiting** (polling): 100% of a CPU core to do nothing. That is what the article means by "non-blocking but synchronous": you never sleep, but *you* have to keep asking.

---

## 3. I/O multiplexing with `select()` (`3_select.c`)

Idea: ask the **kernel** to do the waiting, for **many fds at once**, using **one** blocking call.

```c
fd_set rd = master;                                   // set of fds I care about
int ready = select(maxfd + 1, &rd, NULL, NULL, NULL); // sleeps until >= 1 is ready
for (int fd = 0; fd <= maxfd; fd++)
    if (FD_ISSET(fd, &rd)) { /* this one is ready: accept or recv */ }
```

The thread sleeps (0% CPU in the demo) and wakes only when something happens:

```
[ 0.636s] select() woke up: 1 fd ready, scanning 6 fds to find them
[ 0.636s] fd=5 sent 6 bytes, replying +PONG
```

Notice **"scanning 6 fds to find them"**. `select()` returns only the **count** of ready fds, not which ones. You must loop over all of them with `FD_ISSET`.

### A correction to the article

The article says `select()` "still doesn't solve the problem of busy-wait". With a `NULL` timeout, as in this demo, `select()` **sleeps** and the CPU stays at ~0% (measured above). The real weaknesses of `select()` are different:

1. **O(n) per wakeup**: you scan every fd even if only one is ready.
2. **Copying**: the whole `fd_set` is copied to the kernel and back on every call (that is why we do `rd = master`).
3. **Hard limit**: `FD_SETSIZE` is 1024 fds on Linux.

(Polling would come back only if you called `select()` with a zero timeout in a loop.)

---

## 4. `epoll`: the event loop Redis uses on Linux (`4_epoll.c`)

`epoll` fixes the three weaknesses above:

```c
int ep = epoll_create1(0);
epoll_ctl(ep, EPOLL_CTL_ADD, fd, &ev);          // register each fd ONCE
...
int n = epoll_wait(ep, events, 64, -1);         // sleep; returns ONLY the ready ones
for (int i = 0; i < n; i++) handle(events[i].data.fd);
```

| | `select` | `epoll` |
|---|---|---|
| Registering fds | re-sent on every call | registered once, kept in the kernel |
| What you get back | a count; you scan all fds | the list of ready fds only |
| Cost per wakeup | O(total fds) | O(ready fds) |
| Max fds | 1024 | limited by memory/ulimit |

The log shows the difference:

```
[ 0.633s] epoll_wait() woke up: 1 ready fd(s), handed over directly
```

Same idea as `select()`, but the kernel hands you the exact fd. With 100,000 idle connections and 3 active ones, you handle 3, not 100,000.

(macOS/BSD use `kqueue`, Windows uses IOCP. Redis picks the best one at compile time through its `ae` library.)

---

## 5. Putting it together: why Redis is fast with ONE thread

Redis's command loop is essentially `4_epoll.c`:

```
while (server is running):
    ready_clients = epoll_wait(...)          # sleep until something happens
    for each ready client:
        read the request (non-blocking)
        execute the command (in RAM, microseconds)
        write the reply
```

- **No thread-per-client**: no thread stacks, no context-switch storm.
- **No busy-waiting**: the thread sleeps in `epoll_wait()` when idle.
- **No locks**: one thread owns the data, so there are no races and no mutexes.
- **Commands are tiny** (RAM access), so handling one client at a time is fast enough.

The trade-off: a slow command (like `KEYS *` on millions of keys) blocks **everybody**, because there is only one thread.

### Note on "async I/O"

`select`/`epoll` tell you "this fd is **ready**, you can read now" and you still do the `recv()` yourself. That is *readiness notification* (synchronous I/O multiplexing). **True async I/O** (Linux `io_uring`, Windows IOCP) says "do this read for me and tell me when it's **done**". Redis uses the first style.

---

## 6. How this connects to your threaded server

| Design | Waits with | Scales to | Needs mutex? |
|---|---|---|---|
| Single thread, blocking | `recv` per client | 1 client at a time | No |
| Thread per client (yours) | `recv` in each thread | hundreds to a few thousand | **Yes**, for shared data |
| Non-blocking polling | spinning | works, wastes 100% CPU | No |
| `select` loop | `select` | ~1000 fds | No |
| `epoll` loop (Redis) | `epoll_wait` | 100,000+ fds | No |

For the CodeCrafters challenge, both threads and `epoll` pass the "concurrent clients" stage. The `epoll` version is the one that matches how real Redis works.

---

## Files

| File | Purpose |
|---|---|
| `common.h` | timestamped `LOG()` and `make_listener()` shared by all demos |
| `1_blocking.c` | blocking, single thread |
| `2_nonblocking.c` | `O_NONBLOCK` polling loop with a spin/CPU counter |
| `3_select.c` | `select()` multiplexing |
| `4_epoll.c` | `epoll` event loop |
| `test_clients.py` | idle client A + PING client B experiment |
| `run_demo.sh` | compiles and runs the experiment on each server |
