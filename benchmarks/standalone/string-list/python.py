import ctypes as c, sys
f=c.CDLL(sys.argv[1]).words_hash
f.argtypes=[c.POINTER(c.c_char_p),c.c_size_t]
f.restype=c.c_uint
a=(c.c_char_p*4)(*(v.encode() for v in ["","café","green","head\u0000tail"]))
out=0
for i in range(4096): out=(out*31+f(a,4)+i)%1000003
print("short",out)

a=(c.c_char_p*4)(*(v.encode() for v in ["","éééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééé","woodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwood","head\u0000tailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtail"]))
out=0
for i in range(4096): out=(out*31+f(a,4)+i)%1000003
print("long",out)
