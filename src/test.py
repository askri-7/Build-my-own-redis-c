from pwn import *

context.log_level = "debug"

redis = remote("localhost", 6379 );
payload = b"*5\r\n$3\r\nSET\r\n$4\r\npear\r\n$10\r\nstrawberry\r\n$2\r\nPX\r\n$3\r\n100\r\n" 

redis.send(payload)
redis.recv()
redis.close()