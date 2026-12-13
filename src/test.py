from pwn import *

context.log_level = "debug"

redis = remote("localhost", 6379 )
payload = b"*5\r\n$3\r\nSET\r\n$9\r\npineapple\r\n$9\r\nraspberry\r\n$2\r\nPX\r\n$3\r\n10000\r\n" 
#payload = b"-batata mustach\r\n"
redis.send(payload)
sleep(0.03)
payload1 = b"*2\r\n$3\r\nGET\r\n$9\r\npineapple\r\n"
redis.sendlineafter(b'+OK\r\n',payload1)
redis.recv()
redis.close()