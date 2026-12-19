// json-post-route (go entry) -- standard library only (net/http).
//
// Build:  go build -o json-post-route.exe .
// Run:    json-post-route.exe [port]        (default 8080)
//
// Contract, identical in every language entry:
//   GET /healthz -> 200 text/plain "ok"
//   POST /echo {"name":"<s>","score":<int>,"ok":<bool>}
//     -> 200 application/json {"name":"<s>","score":<score+1>,"ok":<bool>}
//     -> 400 text/plain "bad request" (missing / wrong-typed field)
//   anything else -> 404 text/plain "not found"
//
// Binds 127.0.0.1 only. The JSON body is scanned by hand (no JSON library):
// "name" is a string without escapes, "score" an integer, "ok" true/false.

package main

import (
	"fmt"
	"io"
	"net/http"
	"os"
	"strconv"
	"strings"
)

type parsed struct {
	name  string
	score int64
	ok    bool
	valid bool
}

func skipSpaces(body string, i int) int {
	for i < len(body) {
		switch body[i] {
		case ' ', '\t', '\r', '\n':
			i++
		default:
			return i
		}
	}
	return i
}

func parseString(body string, i int) (string, int, bool) {
	if i >= len(body) || body[i] != '"' {
		return "", i, false
	}
	i++
	start := i
	for i < len(body) && body[i] != '"' {
		if body[i] == '\\' {
			return "", i, false
		}
		i++
	}
	if i >= len(body) {
		return "", i, false
	}
	return body[start:i], i + 1, true
}

func parseInt(body string, i int) (int64, int, bool) {
	sign := int64(1)
	if i < len(body) && body[i] == '-' {
		sign = -1
		i++
	}
	var value int64
	digits := 0
	for i < len(body) && body[i] >= '0' && body[i] <= '9' {
		value = value*10 + int64(body[i]-'0')
		digits++
		i++
	}
	if digits == 0 {
		return 0, i, false
	}
	return sign * value, i, true
}

func parseBool(body string, i int) (bool, int, bool) {
	if strings.HasPrefix(body[i:], "true") {
		return true, i + 4, true
	}
	if strings.HasPrefix(body[i:], "false") {
		return false, i + 5, true
	}
	return false, i, false
}

func skipValue(body string, i int) (int, bool) {
	if i < len(body) && body[i] == '"' {
		_, next, ok := parseString(body, i)
		return next, ok
	}
	if strings.HasPrefix(body[i:], "true") {
		return i + 4, true
	}
	if strings.HasPrefix(body[i:], "false") {
		return i + 5, true
	}
	if strings.HasPrefix(body[i:], "null") {
		return i + 4, true
	}
	n := 0
	for i < len(body) && strings.IndexByte("-0123456789.eE+", body[i]) >= 0 {
		i++
		n++
	}
	return i, n > 0
}

func parseBody(body string) parsed {
	result := parsed{}
	seenName := false
	seenScore := false
	seenOk := false
	i := skipSpaces(body, 0)
	if i >= len(body) || body[i] != '{' {
		return result
	}
	i++
	i = skipSpaces(body, i)
	if i < len(body) && body[i] == '}' {
		i = skipSpaces(body, i+1)
		if i != len(body) {
			return result
		}
		return result // {} -- every field is missing, so invalid
	}
	for {
		i = skipSpaces(body, i)
		key, next, ok := parseString(body, i)
		if !ok {
			return result
		}
		i = skipSpaces(body, next)
		if i >= len(body) || body[i] != ':' {
			return result
		}
		i = skipSpaces(body, i+1)
		switch key {
		case "name":
			value, after, ok := parseString(body, i)
			if !ok {
				return result
			}
			result.name = value
			seenName = true
			i = after
		case "score":
			value, after, ok := parseInt(body, i)
			if !ok {
				return result
			}
			result.score = value
			seenScore = true
			i = after
		case "ok":
			value, after, ok := parseBool(body, i)
			if !ok {
				return result
			}
			result.ok = value
			seenOk = true
			i = after
		default:
			after, ok := skipValue(body, i)
			if !ok {
				return result
			}
			i = after
		}
		i = skipSpaces(body, i)
		if i < len(body) && body[i] == ',' {
			i++
			continue
		}
		if i < len(body) && body[i] == '}' {
			i++
			break
		}
		return result
	}
	i = skipSpaces(body, i)
	if i != len(body) {
		return result
	}
	result.valid = seenName && seenScore && seenOk
	return result
}

func respond(w http.ResponseWriter, status int, contentType string, body string) {
	w.Header().Set("Content-Type", contentType)
	w.Header().Set("Content-Length", strconv.Itoa(len(body)))
	w.WriteHeader(status)
	io.WriteString(w, body)
}

func handler(w http.ResponseWriter, r *http.Request) {
	raw, _ := io.ReadAll(r.Body)
	body := string(raw)
	if r.Method == "GET" && r.URL.Path == "/healthz" {
		respond(w, http.StatusOK, "text/plain", "ok")
	} else if r.Method == "POST" && r.URL.Path == "/echo" {
		parsed := parseBody(body)
		if parsed.valid {
			okText := "false"
			if parsed.ok {
				okText = "true"
			}
			out := "{\"name\":\"" + parsed.name + "\",\"score\":" +
				strconv.FormatInt(parsed.score+1, 10) + ",\"ok\":" + okText + "}"
			respond(w, http.StatusOK, "application/json", out)
		} else {
			respond(w, http.StatusBadRequest, "text/plain", "bad request")
		}
	} else {
		respond(w, http.StatusNotFound, "text/plain", "not found")
	}
}

func main() {
	port := 8080
	if len(os.Args) > 1 {
		if parsed, err := strconv.Atoi(os.Args[1]); err == nil {
			port = parsed
		}
	}

	mux := http.NewServeMux()
	mux.HandleFunc("/", handler)

	address := fmt.Sprintf("127.0.0.1:%d", port)
	fmt.Printf("listening on http://%s\n", address)
	if err := http.ListenAndServe(address, mux); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
