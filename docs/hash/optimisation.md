```
 client (redis-cli / tester)
        │  TCP
        ▼
┌──────────────────────────────┐
│ 1. NETWORK  (main)           │  socket, bind, listen, epoll loop
│    accepts clients, waits    │  one thread handles all clients
│    for readable sockets      │
└──────────────┬───────────────┘
               │ fd is ready
               ▼
┌──────────────────────────────┐
│ 2. PARSER  (command_parser)  │  raw bytes "*3\r\n$3\r\nSET..."
│    RESP text -> arguments[]  │  -> ["SET","foo","bar"]
└──────────────┬───────────────┘
               │ arguments[], nb_args
               ▼
┌──────────────────────────────┐
│ 3. COMMANDS (client_handler) │  if ECHO / SET / GET / PING
│    decides what to do and    │  builds the reply and send()s it
│    formats the reply         │
└──────────────┬───────────────┘
               │ dictAdd / dictFind / dictDelete
               ▼
┌──────────────────────────────┐
│ 4. STORAGE  (dict)           │  hash table with chaining
│    knows nothing about       │  only keys, values, expiry
│    sockets or RESP           │
└──────────────────────────────┘
```

```
table (global)
 ├─ size = 8
 ├─ used = 3
 └─ buckets ──► [0] NULL
                [1] ──► entry("foo") ──► entry("x") ──► NULL    collision chain
                [2] NULL
                [3] ──► entry("name") ──► NULL
                ...
```                