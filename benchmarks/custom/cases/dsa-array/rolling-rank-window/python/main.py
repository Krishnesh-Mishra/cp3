a = [i * 97 % 1009 - 504 for i in range(4096)]
trace = 0
for k in range(60000):
    p, n = 1 + k * 187 % 3711, 3 + k * 67 % 257
    if k % 2 == 0:
        saved = a[p]
        a[p:p+n-1] = a[p+1:p+n]
        a[p+n-1] = saved
    else:
        saved = a[p+n-1]
        a[p+1:p+n] = a[p:p+n-1]
        a[p] = saved
    trace += (1 + k % 17) * a[p + k % n]
print(trace)
print(sum((1 + i % 251) * x for i, x in enumerate(a)))
