package main

import "fmt"

type Rate struct { cents int64 }
type Route struct { base int64; extra *Rate }

func surcharge(rate *Rate) int64 {
    if rate == nil { return 0 }
    return rate.cents
}

func main() {
    var rates [41]Rate
    for k := range rates { rates[k].cents = int64(15 + k * 13 % 97) }
    routes := make([]Route, 32768)
    for i := range routes {
        routes[i].base = int64(125 + i * 17 % 600)
        if i % 4 != 0 { routes[i].extra = &rates[i * 11 % 41] }
    }
    var total int64
    for day := 0; day < 80; day++ {
        for q := 0; q < 32768; q++ {
            r := &routes[(q * 257 + day * 19) % 32768]
            total += (r.base + surcharge(r.extra)) * int64(1 + (q + day) % 7)
        }
    }
    fmt.Println(total)
}
