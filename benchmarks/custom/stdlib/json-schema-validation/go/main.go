// json-schema-validation (go entry) -- generate DOCS JSON texts, parse each
// with encoding/json into map[string]any, and validate the result against a
// schema-as-data structure defined below. Prints six comma-joined counts:
// valid,missing,type,enum,range,item.
//
// Build:  go build -o json-schema-validation.exe main.go
// Run:    json-schema-validation.exe
// Expected output: 35232,937,923,994,966,948 (see the task README).
//
// Generation (identical in every language): doc i (0 <= i < 40000) is
// {"id":i,"name":NAMES[i%4],"score":(i*29)%100000,"tags":["t"+(i%10),"x"],
// "profile":{"age":18+(i%60),"active":true}}, built as JSON text. A separate
// LCG32 (seed 305419896, a=1664525, c=1013904223, mod 2^32) advances once per
// doc: if next()%100 < 12 the doc is defective and a second draw picks the
// class next()%5 (0 missing, 1 type, 2 enum, 3 range, 4 item-type), with the
// exact injection rules in the README. The validator checks in the global
// class order missing -> type -> enum -> range -> item-type and counts only
// the first failure per doc.

package main

import (
	"encoding/json"
	"fmt"
	"math"
	"strconv"
	"strings"
)

const docs = 40000

var names = []string{"alpha", "beta", "gamma", "delta"}

// FieldSpec is one schema-as-data field. Field order is the check order
// within each failure class.
type FieldSpec struct {
	Name     string
	Type     string
	Required bool
	HasRange bool
	Min      int64
	Max      int64
	Enum     []string
	Item     string
	HasItem  bool
	Fields   []FieldSpec
}

var schemaFields = []FieldSpec{
	{Name: "id", Type: "integer", Required: true, HasRange: true, Min: 0, Max: 1000000},
	{Name: "name", Type: "string", Required: true, Enum: names},
	{Name: "score", Type: "integer", Required: true, HasRange: true, Min: 0, Max: 100000},
	{Name: "tags", Type: "array", Required: true, Item: "string", HasItem: true},
	{Name: "profile", Type: "object", Required: true, Fields: []FieldSpec{
		{Name: "age", Type: "integer", Required: true, HasRange: true, Min: 0, Max: 120},
		{Name: "active", Type: "boolean", Required: true},
	}},
}

type flatField struct {
	path string
	spec FieldSpec
}

func flatten(fields []FieldSpec, prefix string, out []flatField) []flatField {
	for _, spec := range fields {
		path := prefix + spec.Name
		out = append(out, flatField{path: path, spec: spec})
		if spec.Fields != nil {
			out = flatten(spec.Fields, path+".", out)
		}
	}
	return out
}

var flat = flatten(schemaFields, "", nil)

const (
	lookupOK = iota
	lookupMissing
	lookupSkip
)

func lookup(doc map[string]any, path string) (any, int) {
	parts := strings.Split(path, ".")
	var cur any = doc
	for _, part := range parts[:len(parts)-1] {
		obj, ok := cur.(map[string]any)
		if !ok {
			return nil, lookupSkip
		}
		next, ok := obj[part]
		if !ok {
			return nil, lookupSkip
		}
		cur = next
	}
	obj, ok := cur.(map[string]any)
	if !ok {
		return nil, lookupSkip
	}
	value, ok := obj[parts[len(parts)-1]]
	if !ok {
		return nil, lookupMissing
	}
	return value, lookupOK
}

func typeMatches(value any, typeName string) bool {
	switch typeName {
	case "integer":
		f, ok := value.(float64)
		return ok && f == math.Trunc(f)
	case "string":
		_, ok := value.(string)
		return ok
	case "boolean":
		_, ok := value.(bool)
		return ok
	case "array":
		_, ok := value.([]any)
		return ok
	case "object":
		_, ok := value.(map[string]any)
		return ok
	}
	return false
}

func classify(doc map[string]any) int {
	// 1: missing, in flattened field order.
	for _, f := range flat {
		if f.spec.Required {
			if _, status := lookup(doc, f.path); status == lookupMissing {
				return 1
			}
		}
	}
	// 2: type, in the same field order.
	for _, f := range flat {
		value, status := lookup(doc, f.path)
		if status != lookupOK {
			continue
		}
		if !typeMatches(value, f.spec.Type) {
			return 2
		}
	}
	// 3: enum.
	for _, f := range flat {
		if f.spec.Enum != nil {
			value, status := lookup(doc, f.path)
			if status != lookupOK {
				continue
			}
			s, _ := value.(string)
			found := false
			for _, allowed := range f.spec.Enum {
				if s == allowed {
					found = true
					break
				}
			}
			if !found {
				return 3
			}
		}
	}
	// 4: range.
	for _, f := range flat {
		if f.spec.HasRange {
			value, status := lookup(doc, f.path)
			if status != lookupOK {
				continue
			}
			n, _ := value.(float64)
			if n < float64(f.spec.Min) || n > float64(f.spec.Max) {
				return 4
			}
		}
	}
	// 5: item-type.
	for _, f := range flat {
		if f.spec.HasItem {
			value, status := lookup(doc, f.path)
			if status != lookupOK {
				continue
			}
			for _, element := range value.([]any) {
				if !typeMatches(element, f.spec.Item) {
					return 5
				}
			}
		}
	}
	return 0
}

type lcg32 struct{ state uint32 }

func (l *lcg32) next() uint32 {
	l.state = l.state*1664525 + 1013904223
	return l.state
}

func buildText(i, defect int) string {
	// defect: -1 none, else 0..4. Fragment values are ready JSON text.
	idFrag := strconv.Itoa(i)
	nameFrag := `"` + names[i%4] + `"`
	scoreFrag := strconv.Itoa((i * 29) % 100000)
	tagsFrag := `["t` + strconv.Itoa(i%10) + `","x"]`
	ageFrag := strconv.Itoa(18 + (i % 60))

	missingChoice := -1
	if defect == 0 {
		missingChoice = i % 5
	}
	if defect == 1 {
		switch i % 3 { // 0 id, 1 score, 2 profile.age
		case 0:
			idFrag = `"bad"`
		case 1:
			scoreFrag = `"bad"`
		default:
			ageFrag = `"bad"`
		}
	} else if defect == 2 {
		nameFrag = `"omega"`
	} else if defect == 3 {
		if i%2 == 0 {
			scoreFrag = "100001"
		} else {
			ageFrag = "121"
		}
	} else if defect == 4 {
		tagsFrag = `[7,"x"]`
	}

	var b strings.Builder
	b.WriteByte('{')
	first := true
	add := func(part string) {
		if !first {
			b.WriteByte(',')
		}
		first = false
		b.WriteString(part)
	}
	if missingChoice != 0 {
		add(`"id":` + idFrag)
	}
	if missingChoice != 1 {
		add(`"name":` + nameFrag)
	}
	if missingChoice != 2 {
		add(`"score":` + scoreFrag)
	}
	if missingChoice != 3 {
		add(`"tags":` + tagsFrag)
	}
	if missingChoice != 4 {
		add(`"profile":{"age":` + ageFrag + `,"active":true}`)
	} else {
		add(`"profile":{"active":true}`)
	}
	b.WriteByte('}')
	return b.String()
}

func main() {
	counts := [6]int{}
	rng := lcg32{state: 305419896}
	for i := 0; i < docs; i++ {
		defect := -1
		if rng.next()%100 < 12 {
			defect = int(rng.next() % 5)
		}
		var doc map[string]any
		if err := json.Unmarshal([]byte(buildText(i, defect)), &doc); err != nil {
			panic(err)
		}
		counts[classify(doc)]++
	}
	fmt.Printf("%d,%d,%d,%d,%d,%d\n",
		counts[0], counts[1], counts[2], counts[3], counts[4], counts[5])
}
