# Redis Server in C: Threaded Version

A minimal Redis-like server that answers `PING` with `+PONG`, handling **several clients at the same time** using POSIX threads (`pthread`).

This document explains:

1. [How the program works](#1-how-the-program-works)
2. [Syntax of every important call](#2-syntax-reference)
3. [What threads are and how to use them](#3-threads)
4. [Mutexes and why they exist](#4-mutexes)
5. [Bugs in the current code and the fixes](#5-known-bugs-and-fixes)
6. [Corrected full version](#6-corrected-version)
7. [Build and test](#7-build-and-test)

---

## 1. How the program works

```
main thread                         one thread per client
-----------                         ---------------------
socket()
setsockopt(SO_REUSEADDR)
bind(6379)
listen()
loop:
  accept()  ---- new client_fd ---> client_handler(fd)
  malloc(arg)                          loop:
  pthread_create()                       recv()
  (go back to accept)                    for each "PING": send("+PONG\r\n")
                                       close(fd), free(arg)
```

- The **main thread** only does one job: wait for new connections with `accept()`.
- Each accepted connection gets its own **worker thread** that talks to that client until it disconnects.
- Because every client has its own thread, one slow or idle client does not block the others. (In the single-threaded version, `accept()`/`recv()` blocked everything.)

### The protocol (RESP)

A real client sends `PING` as:

```
*1\r\n$4\r\nPING\r\n
```

and expects the reply `+PONG\r\n` (`+` means "simple string").
This version cheats: it searches the received bytes for the text `PING` with `strstr` and replies once per occurrence. That is enough for the early stages, but a real parser is needed later (for `ECHO`, `SET`, `GET`...).

---

## 2. Syntax reference

### Includes

| Header | Provides |
|---|---|
| `<stdio.h>` | `printf`, `setbuf` |
| `<stdlib.h>` | `malloc`, `free` |
| `<sys/socket.h>` | `socket`, `bind`, `listen`, `accept`, `recv`, `send`, `setsockopt` |
| `<netinet/in.h>` | `struct sockaddr_in`, `htons`, `htonl`, `INADDR_ANY` |
| `<string.h>` | `strstr`, `strlen`, `strerror` |
| `<errno.h>` | `errno` (last error code) |
| `<unistd.h>` | `close` |
| `<pthread.h>` | all `pthread_*` functions |

### Socket calls

```c
int fd = socket(AF_INET, SOCK_STREAM, 0);
```
Asks the kernel for a TCP/IPv4 socket. Returns a file descriptor, or `-1` on error.

```c
setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
```
Lets you restart the server immediately without `Address already in use`.

```c
struct sockaddr_in serv_addr = {
    .sin_family = AF_INET,
    .sin_port   = htons(6379),
    .sin_addr   = { htonl(INADDR_ANY) },
};
```
Describes the address to bind. `htons`/`htonl` convert numbers to **network byte order** (big-endian). `INADDR_ANY` = listen on all interfaces.

```c
bind(fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr));
```
Attaches the socket to port 6379.

```c
listen(fd, backlog);
```
Switches the socket to listening mode. The kernel completes TCP handshakes and queues up to `backlog` ready connections.

```c
int client_fd = accept(fd, (struct sockaddr *)&client_addr, &client_addr_len);
```
Blocks until a connection is ready, then returns a **new** descriptor for that client. `client_addr_len` must be a `socklen_t` and must be reset to `sizeof(client_addr)` before each call.

```c
ssize_t n = recv(fd, buf, size, 0);
```
Reads up to `size` bytes. Returns `n > 0` bytes read, `0` if the client closed the connection, `-1` on error.

```c
send(fd, data, len, 0);
```
Copies `data` into the kernel send buffer. Returns bytes sent or `-1`.

### The argument struct

```c
typedef struct {
    int id;
    int fd;
} client_thread_arg;
```

A thread function receives **one** `void *` argument. To pass several values (here `id` and `fd`), we pack them in a struct, allocate it on the **heap** with `malloc`, and pass its pointer. The thread frees it when done.

Why heap and not a local variable? A local variable in the `while` loop of `main` is overwritten on the next iteration, which could change the data while the thread is still reading it. Heap memory stays valid until `free`.

---

## 3. Threads

### What is a thread?

A **process** is a running program with its own memory. A **thread** is an independent line of execution **inside** a process.

```
Process
├── code, global variables, heap     <- SHARED by all threads
├── thread 1: own stack, own registers
├── thread 2: own stack, own registers
└── thread 3: own stack, own registers
```

- Threads **share**: global variables, the heap, open file descriptors.
- Threads **do not share**: their stack (local variables) or CPU registers.
- The OS scheduler runs them in parallel on several CPU cores, or interleaves them on one core.

Compared with processes (`fork`), threads are lighter to create and share memory easily. The price: shared memory means you can create **race conditions** (see mutexes below).

### The pthread API

```c
#include <pthread.h>

pthread_t tid;
int rc = pthread_create(&tid, NULL, function, arg);
```

| Parameter | Meaning |
|---|---|
| `&tid` | Output: the thread's identifier |
| `NULL` | Attributes (default) |
| `function` | Must have the signature `void *function(void *arg)` |
| `arg` | The pointer given to the function |

Returns `0` on success, an error number (not `errno`) on failure. **Always check it.**

```c
pthread_join(tid, &retval);   // wait for a thread to finish
pthread_detach(tid);          // let it clean itself up, no join needed
pthread_exit(retval);         // end the calling thread (return does the same)
pthread_self();               // id of the calling thread
```

### join or detach?

Every thread must be either **joined** or **detached**, otherwise its resources leak until the process exits.

- **`pthread_join`**: you wait for the thread and can read its return value. Use when you need the result or a clean shutdown.
- **`pthread_detach`**: fire-and-forget. Use for a server where you never wait for individual clients. **This is the right choice here.**

### Compiling

Threads need linking against the pthread library:

```bash
gcc main.c -o redis -pthread
```

With CMake (the CodeCrafters template), add to `CMakeLists.txt`:

```cmake
find_package(Threads REQUIRED)
target_link_libraries(redis Threads::Threads)
```

---

## 4. Mutexes

### The problem: race conditions

Because threads share memory, two threads touching the same variable can corrupt it. Example: a global counter of connected clients.

```c
int clients = 0;

void *handler(void *arg) {
    clients++;      // looks like 1 operation
    ...
}
```

`clients++` is really **three** steps: read, add 1, write back.

```
Thread A reads 5
Thread B reads 5
Thread A writes 6
Thread B writes 6    <- expected 7, got 6: one update lost
```

This is a **race condition**: the result depends on timing, so it fails randomly and is very hard to debug.

### The solution: a mutex

A **mutex** (*mutual exclusion*) is a lock. Only one thread can hold it at a time. Code between `lock` and `unlock` is a **critical section** that only one thread runs at once.

```c
pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;   // static init
int clients = 0;

void *handler(void *arg) {
    pthread_mutex_lock(&lock);      // wait here if another thread holds it
    clients++;                      // critical section
    pthread_mutex_unlock(&lock);    // release

    ...
}
```

Now the timeline becomes:

```
Thread A locks, reads 5, writes 6, unlocks
Thread B (was waiting) locks, reads 6, writes 7, unlocks
```

### Mutex API

```c
pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;  // or pthread_mutex_init(&m, NULL)
pthread_mutex_lock(&m);
pthread_mutex_unlock(&m);
pthread_mutex_trylock(&m);   // returns EBUSY instead of waiting
pthread_mutex_destroy(&m);   // when finished with a dynamically initialized mutex
```

### Rules and pitfalls

1. **Keep critical sections short.** While you hold the lock, other threads wait. Never call `recv()` or `accept()` (which block) while holding a mutex.
2. **Always unlock**, including on error paths (`break`, `return`). A forgotten unlock freezes every other thread.
3. **Deadlock**: thread A holds lock 1 and wants lock 2, thread B holds lock 2 and wants lock 1. Both wait forever. Prevention: always take multiple locks **in the same order**.
4. **Do not lock twice** from the same thread with a normal mutex: it deadlocks itself.
5. Protect **every** access to the shared data (reads too), not only writes.

### Where a mutex will matter in this project

Right now the PING-only server shares **no data** between clients, so no mutex is needed. That changes as soon as you implement `SET` / `GET`:

```c
// shared by all client threads
typedef struct { char key[64]; char value[256]; } entry;
entry store[1000];
int   store_size = 0;
pthread_mutex_t store_lock = PTHREAD_MUTEX_INITIALIZER;

void set_value(const char *k, const char *v) {
    pthread_mutex_lock(&store_lock);
    /* find or insert the key in store[] */
    pthread_mutex_unlock(&store_lock);
}
```

Without the lock, two clients doing `SET` at the same moment could corrupt the table.

(Real Redis avoids this by being single-threaded with an event loop (`epoll`), so no locks are needed. Threads plus a mutex is the alternative design.)

---

## 5. Known bugs and fixes

These are in the current version and should be fixed.

| # | Bug | Why it is a problem | Fix |
|---|---|---|---|
| 1 | `char buff[MAX_SIZE-1]` then `buff[message_len] = '\0'` | If `recv` returns 1023 bytes, writing at index 1023 is **out of bounds** (buffer overflow) | Declare `char buff[MAX_SIZE]` and keep `recv(fd, buff, MAX_SIZE-1, 0)` |
| 2 | `args->id = thread_ids[i]` | `thread_ids` is **never initialized**: you copy garbage | Use `args->id = i;` (or drop `id`) |
| 3 | `pthread_join(thread_ids[i], NULL)` | Joins on the wrong array. Must be `threads[i]` (a `pthread_t`) | Use `threads[i]`, or better: detach threads |
| 4 | `threads[MAX_THREADS]`, `i++` forever | After 500 clients, `threads[i]` writes **past the array** | Do not store threads at all: call `pthread_detach` |
| 5 | The join loop after `while(accept(...))` | It is **unreachable**: the loop never ends normally | Remove it once threads are detached |
| 6 | `while((client_fd = accept(...)))` | Any non-zero value (including `-1`) keeps looping; the error check is inside the body | Use `while (1)` and check `-1` explicitly |
| 7 | `int client_addr_len` | `accept` expects `socklen_t`, and the value must be reset each call | `socklen_t len = sizeof(client_addr);` inside the loop |
| 8 | `pthread_create` return value ignored | On failure, `args` and `client_fd` leak | Check it, `free` and `close` on error |
| 9 | `pthread_exit` at end of handler | Works, but `return NULL;` is simpler and equivalent | `return NULL;` |
| 10 | `strstr` counting `"PING"` | Also matches `ping` inside other data; fine for now, wrong for real RESP | Parse RESP properly in later stages |
| 11 | `listen` backlog of 5 | Small under load | Use `SOMAXCONN` |

---

## 6. Corrected version

```c
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <pthread.h>

#define MAX_SIZE 1024

typedef struct {
    int id;
    int fd;
} client_thread_arg;

static void *client_handler(void *arg)
{
    client_thread_arg *args = (client_thread_arg *)arg;
    int fd = args->fd;
    free(args);                       // copy what we need, free right away

    char buff[MAX_SIZE];              // room for the '\0'
    const char *response = "+PONG\r\n";
    const char *request  = "PING";

    while (1) {
        ssize_t n = recv(fd, buff, MAX_SIZE - 1, 0);
        if (n <= 0) break;            // 0 = client closed, <0 = error
        buff[n] = '\0';

        char *ptr = buff;
        while ((ptr = strstr(ptr, request)) != NULL) {
            ptr += strlen(request);
            if (send(fd, response, strlen(response), 0) == -1) {
                printf("Send failed: %s\n", strerror(errno));
                break;
            }
        }
    }

    close(fd);
    return NULL;
}

int main(void)
{
    setbuf(stdout, NULL);
    setbuf(stderr, NULL);

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1) {
        printf("Socket creation failed: %s\n", strerror(errno));
        return 1;
    }

    int reuse = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
        printf("SO_REUSEADDR failed: %s\n", strerror(errno));
        return 1;
    }

    struct sockaddr_in serv_addr = {
        .sin_family = AF_INET,
        .sin_port   = htons(6379),
        .sin_addr   = { htonl(INADDR_ANY) },
    };

    if (bind(server_fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) != 0) {
        printf("Bind failed: %s\n", strerror(errno));
        return 1;
    }

    if (listen(server_fd, SOMAXCONN) != 0) {
        printf("Listen failed: %s\n", strerror(errno));
        return 1;
    }
    printf("Waiting for clients to connect...\n");

    int next_id = 0;
    while (1) {
        struct sockaddr_in client_addr;
        socklen_t client_addr_len = sizeof(client_addr);

        int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_addr_len);
        if (client_fd == -1) {
            printf("Accept failed: %s\n", strerror(errno));
            continue;                 // do not kill the server for one bad accept
        }
        printf("Client connected\n");

        client_thread_arg *args = malloc(sizeof(*args));
        if (!args) { close(client_fd); continue; }
        args->id = next_id++;
        args->fd = client_fd;

        pthread_t tid;
        int rc = pthread_create(&tid, NULL, client_handler, args);
        if (rc != 0) {
            printf("pthread_create failed: %s\n", strerror(rc));
            free(args);
            close(client_fd);
            continue;
        }
        pthread_detach(tid);          // no join needed, thread cleans itself up
    }

    close(server_fd);                 // not reached; kept for clarity
    return 0;
}
```

Key changes: detached threads (no array, no join, no 500 limit), `buff` sized correctly, `args` freed early, errors handled without leaking, `socklen_t` reset on each `accept`.

---

## 7. Build and test

```bash
gcc main.c -o redis -pthread
./redis
```

In other terminals, test **concurrency**:

```bash
redis-cli PING                       # -> PONG
redis-cli PING                       # second client works at the same time

# open a connection that stays idle, then use another one
nc localhost 6379                    # leave it open, type nothing
redis-cli PING                       # still answers: threads are independent
```

Detect data races (useful once you add shared state and mutexes):

```bash
gcc -g -fsanitize=thread main.c -o redis_tsan -pthread
./redis_tsan
```

---

## Cheat sheet

| Concept | One-line summary |
|---|---|
| Thread | Independent execution path inside a process; shares memory with its siblings |
| `pthread_create` | Start a thread running `void *f(void *)` |
| `pthread_join` | Wait for a thread and collect its result |
| `pthread_detach` | Thread frees itself when done (best for servers) |
| Race condition | Two threads touch shared data without coordination; random wrong results |
| Mutex | A lock so only one thread at a time runs the critical section |
| Deadlock | Threads wait on each other's locks forever; always lock in the same order |
| Heap arg | Pass per-thread data via `malloc`'d struct; the thread frees it |