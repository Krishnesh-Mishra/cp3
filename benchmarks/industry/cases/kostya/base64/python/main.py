import base64
import os
import sys
assert base64.b64encode(b"hello")==b"aGVsbG8=" and base64.b64decode(b"d29ybGQ=")==b"world"
n,k=map(int,sys.argv[1:]);source=b"a"*n;encoded=base64.b64encode(source);decoded=base64.b64decode(encoded)
phase="CP3_KOSTYA_PHASE" in os.environ
if phase: print("@@kostya:start",file=sys.stderr,flush=True)
enc=dec=0
for _ in range(k): enc+=len(base64.b64encode(source))
for _ in range(k): dec+=len(base64.b64decode(encoded))
if phase: print("@@kostya:stop",file=sys.stderr,flush=True)
print("encode",source[:4].decode(),encoded[:4].decode(),enc)
print("decode",encoded[:4].decode(),decoded[:4].decode(),dec)
