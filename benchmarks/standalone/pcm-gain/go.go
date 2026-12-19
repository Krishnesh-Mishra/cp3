package main
/*
#cgo LDFLAGS: -L${SRCDIR} -lpcm
#include "pcm.h"
*/
import "C"
import "fmt"
func main() {
    a := make([]C.int, 1026)
    samples, clipped, digest := int64(0), int64(0), int64(0)
    for r:=0; r<2048; r++ {
        n := [3]int{64,257,1024}[r%3]
        a[0],a[n+1]=-919191,818181
        for i:=0;i<n;i++ { a[i+1]=C.int((r*71+i*311)%65536-32768) }
        clipped += int64(C.pcm_gain(&a[1],C.size_t(n),385,-911))
        if a[0]!=-919191 || a[n+1]!=818181 { panic("sentinel corruption") }
        for i:=0;i<n;i++ { digest=(digest*131+int64(a[i+1])+32768)%1000003 }
        samples+=int64(n)
    }
    fmt.Println(samples,clipped,digest)
}
