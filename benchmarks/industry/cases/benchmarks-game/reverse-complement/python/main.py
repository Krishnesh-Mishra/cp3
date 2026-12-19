import sys
symbols=b"ACGTUMRWSYKVHDBNacgtumrwsykvhdbn"
complements=b"TGCAAKYWSRMBDHVNTGCAAKYWSRMBDHVN"
table=bytes.maketrans(symbols,complements)
record=bytearray()
active=False
out=sys.stdout.buffer
def emit():
    for i in range(len(record),0,-60):
        out.write(record[max(0,i-60):i][::-1]+b"\n")
    record.clear()
for line in sys.stdin.buffer:
    line=line.rstrip(b"\r\n")
    if line.startswith(b">"):
        if active: emit()
        active=True
        out.write(line+b"\n")
    else:
        if not active: raise ValueError("FASTA sequence before header")
        record.extend(line.translate(table))
if active: emit()
