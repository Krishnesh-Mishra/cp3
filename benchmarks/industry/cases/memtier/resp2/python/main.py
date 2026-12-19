import os
import socket
port=int(os.environ["CP3_MEMTIER_PORT"])
value=b"abcdefghijklmnopqrstuvwxyz012345"
with socket.create_connection(("127.0.0.1",port)) as connection, connection.makefile("rb") as reader:
    def command(*args):
        request=f"*{len(args)}\r\n".encode()
        for item in args:
            request+=f"${len(item)}\r\n".encode()+item+b"\r\n"
        connection.sendall(request)
        line=reader.readline()
        if line.startswith(b"+"):return line[1:-2]
        if line.startswith(b"$"):
            n=int(line[1:-2]);body=reader.read(n)
            if reader.read(2)!=b"\r\n":raise ValueError("invalid reply")
            return body
        raise ValueError(f"unexpected response {line!r}")
    sets=gets=0
    for i in range(1,65):
        key=f"cp3:memtier:{i}".encode()
        if command(b"SET",key,value)!=b"OK":raise ValueError("SET failed")
        sets+=1
        for _ in range(3):
            if command(b"GET",key)!=value:raise ValueError("GET mismatch")
            gets+=1
print(f"sets={sets} gets={gets} verified={gets}")
