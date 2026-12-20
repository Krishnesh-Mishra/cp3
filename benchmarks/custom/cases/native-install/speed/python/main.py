from ctypes import CDLL, Structure, c_int, c_char_p, c_double, c_size_t, c_ubyte, POINTER, pointer
import sys


class Point(Structure):
    _fields_ = [("x", c_int), ("y", c_int)]


lib = CDLL(sys.argv[1])
scalar, label, point = lib.scalar, lib.label, lib.point
names = lib.names
names.argtypes = [c_int, POINTER(c_char_p), c_size_t]
write_byte, response, now_ms = lib.write_byte, lib.response, lib.now_ms
scalar.argtypes = [c_int]
label.argtypes = [c_int, c_char_p]
point.argtypes = [c_int, POINTER(Point)]
write_byte.argtypes = [c_int, POINTER(c_ubyte), c_size_t]
response.argtypes, response.restype = [c_int], c_char_p
now_ms.argtypes, now_ms.restype = [], c_double


def run(n):
    p = pointer(Point(7, 19))
    items = (c_char_p * 4)(b"red", b"green", b"blue", b"yellow")
    data = (c_ubyte * 32)()
    total = 0
    start = now_ms()
    for i in range(n):
        total += scalar(i)
    print("scalar", total, now_ms() - start)

    total = 0
    start = now_ms()
    for i in range(n):
        total += label(i, b"abcdefghijklmnopqrstuvwxyz0123456789")
    print("label", total, now_ms() - start)

    total = 0
    start = now_ms()
    for i in range(n):
        total += names(i, items, 4)
    print("names", total, now_ms() - start)

    total = 0
    start = now_ms()
    for i in range(n):
        total += point(i, p)
    print("point", total, now_ms() - start)

    total = 0
    start = now_ms()
    for i in range(n):
        total += write_byte(i, data, 32)
    print("write_byte", total, now_ms() - start)

    total = 0
    start = now_ms()
    for i in range(n):
        total += len(response(i))
    print("response", total, now_ms() - start)


run(16384)
run(524288)
