package main
import "fmt"
func main() {
    a := make([]int32, 4096)
    for i := range a { a[i] = int32(i*97%1009-504) }
    var trace, final int64
    for k := 0; k<60000; k++ {
        p,n:=1+k*187%3711,3+k*67%257
        if k%2==0 {v:=a[p]; copy(a[p:p+n-1],a[p+1:p+n]); a[p+n-1]=v
        } else { v:=a[p+n-1]; copy(a[p+1:p+n],a[p:p+n-1]); a[p]=v }
        trace+=int64(1+k%17)*int64(a[p+k%n])
    }
    for i,x := range a { final+=int64(1+i%251)*int64(x) }
    fmt.Printf("%d\n%d\n",trace,final)
}
