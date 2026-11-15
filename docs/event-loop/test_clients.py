"""
Client A connects and stays IDLE (sends nothing).
Client B connects afterwards and sends PING.

Question: can the server answer B while A is idle?
"""
import socket
import sys
import time

port = int(sys.argv[1])

a = socket.create_connection(("127.0.0.1", port))
print("client A: connected, now idle (sends nothing)")
time.sleep(0.3)

b = socket.create_connection(("127.0.0.1", port))
b.settimeout(2)
b.sendall(b"PING\r\n")
print("client B: connected and sent PING")
t = time.time()

try:
    print(f"client B: got {b.recv(100)!r} after {time.time() - t:.2f}s   <-- served while A idle")
except socket.timeout:
    print("client B: NO reply after 2s   <-- stuck behind idle client A")
    print("client A: now closes its connection...")
    a.close()
    b.settimeout(2)
    try:
        print(f"client B: got {b.recv(100)!r} after {time.time() - t:.2f}s total")
    except socket.timeout:
        print("client B: still nothing")

time.sleep(1.2)   # let the server print its stats line
