from pwn import *

redis = remote("localhost", 6379 );

redis.send("PING\r\n")

redis.interactive()