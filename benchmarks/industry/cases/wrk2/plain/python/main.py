import asyncio
import sys
async def handle(reader,writer):
    try:
        while True:
            headers=await reader.readuntil(b"\r\n\r\n")
            method,path,_=headers.split(b"\r\n",1)[0].split(b" ",2)
            path=path.split(b"?",1)[0]
            if method==b"GET" and path==b"/healthz":status,body="200 OK",b"ok"
            elif method==b"GET" and path==b"/plaintext":status,body="200 OK",b"hello, world!"
            else:status,body="404 Not Found",b"not found"
            response=f"HTTP/1.1 {status}\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: {len(body)}\r\n\r\n".encode()
            writer.write(response+body)
            await writer.drain()
    except (asyncio.IncompleteReadError,ConnectionError):
        pass
    finally:
        writer.close()
        try:await writer.wait_closed()
        except ConnectionError:pass
async def main():
    port=int(sys.argv[1])
    server=await asyncio.start_server(handle,"127.0.0.1",port)
    print(f"READY {port}",flush=True)
    async with server:await server.serve_forever()
asyncio.run(main())
