package main

import (
	"bufio"
	"fmt"
	"io"
	"net"
	"os"
	"strconv"
	"strings"
)

func main() {
	port := os.Getenv("CP3_MEMTIER_PORT")
	connection, e := net.Dial("tcp", "127.0.0.1:"+port)
	if e != nil {
		panic(e)
	}
	defer connection.Close()
	reader, writer := bufio.NewReader(connection), bufio.NewWriter(connection)
	command := func(args ...string) string {
		fmt.Fprintf(writer, "*%d\r\n", len(args))
		for _, arg := range args {
			fmt.Fprintf(writer, "$%d\r\n%s\r\n", len(arg), arg)
		}
		if writer.Flush() != nil {
			panic("send failed")
		}
		line, e := reader.ReadString('\n')
		if e != nil {
			panic(e)
		}
		line = strings.TrimSuffix(line, "\r\n")
		if strings.HasPrefix(line, "+") {
			return line[1:]
		}
		if strings.HasPrefix(line, "$") {
			n, e := strconv.Atoi(line[1:])
			if e != nil || n < 0 {
				panic("invalid bulk reply")
			}
			body := make([]byte, n+2)
			if _, e = io.ReadFull(reader, body); e != nil || string(body[n:]) != "\r\n" {
				panic("invalid reply")
			}
			return string(body[:n])
		}
		panic("unexpected reply")
	}
	value := "abcdefghijklmnopqrstuvwxyz012345"
	sets, gets := 0, 0
	for i := 1; i <= 64; i++ {
		key := fmt.Sprintf("cp3:memtier:%d", i)
		if command("SET", key, value) != "OK" {
			panic("SET failed")
		}
		sets++
		for j := 0; j < 3; j++ {
			if command("GET", key) != value {
				panic("GET mismatch")
			}
			gets++
		}
	}
	fmt.Printf("sets=%d gets=%d verified=%d\n", sets, gets, gets)
}
