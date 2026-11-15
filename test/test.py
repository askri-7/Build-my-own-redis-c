from pwn import *


context.log_level="debug"
p = remote("localhost",6379 )
payload = b"*2\r\n$4\r\nECHO\r\n$9\r\nblueberry\r\n"
p.send(payload)

p.interactive()