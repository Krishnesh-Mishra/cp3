for name,data in [('short',['','café','green','head\x00tail']),('long',['','é'*64,'wood'*65,'head\x00'+'tail'*64])]:
    h=17
    for word in data:
        for b in word.encode().split(b'\0')[0]:
            h=(h*131+b)%1000003
        h=(h*131+257)%1000003
    out=0
    for i in range(4096): out=(out*31+h+i)%1000003
    print(name,out)
