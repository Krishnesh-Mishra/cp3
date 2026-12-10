// json-schema-validation (rust entry) -- generate DOCS JSON texts, parse each
// with a small hand-rolled dynamic parser (Rust's standard library has no
// JSON parser; the parser below follows the same Map/List/scalar design as
// the Java precedent in json-parse-large, written into this entry only), and
// validate the resulting tree against a schema-as-data structure. Prints six
// comma-joined counts: valid,missing,type,enum,range,item.
//
// Build:  rustc -O -o json-schema-validation.exe main.rs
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

const DOCS: i64 = 40_000;
const NAMES: [&str; 4] = ["alpha", "beta", "gamma", "delta"];

// ----- minimal dynamic JSON parser (hand-rolled, this entry only) ----------

#[derive(Debug)]
#[allow(dead_code)]
enum Value {
    Null,
    Bool(bool),
    Int(i64),
    Float(f64),
    Str(String),
    Arr(Vec<Value>),
    Obj(Vec<(String, Value)>),
}

struct Parser<'a> {
    bytes: &'a [u8],
    pos: usize,
}

impl<'a> Parser<'a> {
    fn new(text: &'a str) -> Self {
        Parser { bytes: text.as_bytes(), pos: 0 }
    }

    fn skip_ws(&mut self) {
        while self.pos < self.bytes.len() {
            match self.bytes[self.pos] {
                b' ' | b'\t' | b'\n' | b'\r' => self.pos += 1,
                _ => break,
            }
        }
    }

    fn parse(&mut self) -> Value {
        let v = self.parse_value();
        self.skip_ws();
        assert_eq!(self.pos, self.bytes.len());
        v
    }

    fn parse_value(&mut self) -> Value {
        self.skip_ws();
        match self.bytes[self.pos] {
            b'{' => self.parse_object(),
            b'[' => self.parse_array(),
            b'"' => Value::Str(self.parse_string()),
            b't' => {
                self.expect(b"true");
                Value::Bool(true)
            }
            b'f' => {
                self.expect(b"false");
                Value::Bool(false)
            }
            b'n' => {
                self.expect(b"null");
                Value::Null
            }
            _ => self.parse_number(),
        }
    }

    fn expect(&mut self, lit: &[u8]) {
        assert_eq!(&self.bytes[self.pos..self.pos + lit.len()], lit);
        self.pos += lit.len();
    }

    fn parse_object(&mut self) -> Value {
        self.pos += 1; // '{'
        let mut fields: Vec<(String, Value)> = Vec::new();
        self.skip_ws();
        if self.bytes[self.pos] == b'}' {
            self.pos += 1;
            return Value::Obj(fields);
        }
        loop {
            self.skip_ws();
            let key = self.parse_string();
            self.skip_ws();
            assert_eq!(self.bytes[self.pos], b':');
            self.pos += 1;
            let value = self.parse_value();
            fields.push((key, value));
            self.skip_ws();
            let next = self.bytes[self.pos];
            self.pos += 1;
            if next == b'}' {
                break;
            }
            assert_eq!(next, b',');
        }
        Value::Obj(fields)
    }

    fn parse_array(&mut self) -> Value {
        self.pos += 1; // '['
        let mut items: Vec<Value> = Vec::new();
        self.skip_ws();
        if self.bytes[self.pos] == b']' {
            self.pos += 1;
            return Value::Arr(items);
        }
        loop {
            items.push(self.parse_value());
            self.skip_ws();
            let next = self.bytes[self.pos];
            self.pos += 1;
            if next == b']' {
                break;
            }
            assert_eq!(next, b',');
        }
        Value::Arr(items)
    }

    fn parse_string(&mut self) -> String {
        assert_eq!(self.bytes[self.pos], b'"');
        self.pos += 1;
        let mut out = String::new();
        loop {
            let c = self.bytes[self.pos];
            self.pos += 1;
            if c == b'"' {
                break;
            }
            if c != b'\\' {
                // Generated texts are ASCII; the parser still accepts the
                // raw byte in the common case.
                out.push(c as char);
                continue;
            }
            let e = self.bytes[self.pos];
            self.pos += 1;
            match e {
                b'"' => out.push('"'),
                b'\\' => out.push('\\'),
                b'/' => out.push('/'),
                b'b' => out.push('\u{8}'),
                b'f' => out.push('\u{c}'),
                b'n' => out.push('\n'),
                b'r' => out.push('\r'),
                b't' => out.push('\t'),
                b'u' => {
                    let mut cp: u32 = 0;
                    for _ in 0..4 {
                        let h = self.bytes[self.pos];
                        self.pos += 1;
                        cp *= 16;
                        cp += match h {
                            b'0'..=b'9' => (h - b'0') as u32,
                            b'a'..=b'f' => (h - b'a' + 10) as u32,
                            _ => (h - b'A' + 10) as u32,
                        };
                    }
                    out.push(char::from_u32(cp).unwrap_or('\u{fffd}'));
                }
                _ => panic!("bad escape"),
            }
        }
        out
    }

    fn parse_number(&mut self) -> Value {
        let start = self.pos;
        let mut floating = false;
        while self.pos < self.bytes.len() {
            match self.bytes[self.pos] {
                b'0'..=b'9' | b'-' | b'+' => self.pos += 1,
                b'.' | b'e' | b'E' => {
                    floating = true;
                    self.pos += 1;
                }
                _ => break,
            }
        }
        let tok = std::str::from_utf8(&self.bytes[start..self.pos]).unwrap();
        if floating {
            Value::Float(tok.parse::<f64>().unwrap())
        } else {
            Value::Int(tok.parse::<i64>().unwrap())
        }
    }
}

// ----- schema as data --------------------------------------------------------

struct FieldSpec {
    name: &'static str,
    type_name: &'static str, // integer|string|boolean|array|object
    has_range: bool,
    min: i64,
    max: i64,
    enum_values: &'static [&'static str],
    item: &'static str, // "" = no item rule
    fields: Vec<FieldSpec>,
}

fn int_field(name: &'static str, min: i64, max: i64) -> FieldSpec {
    FieldSpec {
        name,
        type_name: "integer",
        has_range: true,
        min,
        max,
        enum_values: &[],
        item: "",
        fields: Vec::new(),
    }
}

fn plain_field(name: &'static str, type_name: &'static str) -> FieldSpec {
    FieldSpec {
        name,
        type_name,
        has_range: false,
        min: 0,
        max: 0,
        enum_values: &[],
        item: "",
        fields: Vec::new(),
    }
}

fn schema_fields() -> Vec<FieldSpec> {
    let mut name = plain_field("name", "string");
    name.enum_values = &NAMES;
    let mut tags = plain_field("tags", "array");
    tags.item = "string";
    let mut profile = plain_field("profile", "object");
    profile.fields = vec![int_field("age", 0, 120), plain_field("active", "boolean")];
    vec![
        int_field("id", 0, 1_000_000),
        name,
        int_field("score", 0, 100_000),
        tags,
        profile,
    ]
}

struct FlatField<'a> {
    path: String,
    spec: &'a FieldSpec,
}

fn flatten_into<'a>(fields: &'a [FieldSpec], prefix: &str, out: &mut Vec<FlatField<'a>>) {
    for spec in fields {
        let path = format!("{}{}", prefix, spec.name);
        out.push(FlatField { path: path.clone(), spec });
        if !spec.fields.is_empty() {
            flatten_into(&spec.fields, &format!("{}.", path), out);
        }
    }
}

// Lookup status: Found / Missing / Skip (ancestor missing or not an object).
enum Lookup<'a> {
    Found(&'a Value),
    Missing,
    Skip,
}

fn lookup<'a>(doc: &'a Value, path: &str) -> Lookup<'a> {
    let parts: Vec<&str> = path.split('.').collect();
    let mut cur = doc;
    for part in &parts[..parts.len() - 1] {
        match cur {
            Value::Obj(fields) => match fields.iter().find(|(k, _)| k == part) {
                Some((_, v)) => cur = v,
                None => return Lookup::Skip,
            },
            _ => return Lookup::Skip,
        }
    }
    match cur {
        Value::Obj(fields) => match fields.iter().find(|(k, _)| k == &parts[parts.len() - 1]) {
            Some((_, v)) => Lookup::Found(v),
            None => Lookup::Missing,
        },
        _ => Lookup::Skip,
    }
}

fn type_matches(value: &Value, type_name: &str) -> bool {
    match type_name {
        "integer" => match value {
            Value::Int(_) => true,
            Value::Float(f) => *f == f.trunc(),
            _ => false,
        },
        "string" => matches!(value, Value::Str(_)),
        "boolean" => matches!(value, Value::Bool(_)),
        "array" => matches!(value, Value::Arr(_)),
        "object" => matches!(value, Value::Obj(_)),
        _ => false,
    }
}

fn as_int(value: &Value) -> i64 {
    match value {
        Value::Int(n) => *n,
        Value::Float(f) => *f as i64,
        _ => 0,
    }
}

fn classify(doc: &Value, flat: &[FlatField]) -> usize {
    // 1: missing, in flattened field order (every field is required).
    for f in flat {
        if let Lookup::Missing = lookup(doc, &f.path) {
            return 1;
        }
    }
    // 2: type, in the same field order.
    for f in flat {
        if let Lookup::Found(v) = lookup(doc, &f.path) {
            if !type_matches(v, f.spec.type_name) {
                return 2;
            }
        }
    }
    // 3: enum.
    for f in flat {
        if !f.spec.enum_values.is_empty() {
            if let Lookup::Found(Value::Str(s)) = lookup(doc, &f.path) {
                if !f.spec.enum_values.contains(&s.as_str()) {
                    return 3;
                }
            }
        }
    }
    // 4: range.
    for f in flat {
        if f.spec.has_range {
            if let Lookup::Found(v) = lookup(doc, &f.path) {
                let n = as_int(v);
                if n < f.spec.min || n > f.spec.max {
                    return 4;
                }
            }
        }
    }
    // 5: item-type.
    for f in flat {
        if !f.spec.item.is_empty() {
            if let Lookup::Found(Value::Arr(items)) = lookup(doc, &f.path) {
                for element in items {
                    if !type_matches(element, f.spec.item) {
                        return 5;
                    }
                }
            }
        }
    }
    0
}

// ----- generation ------------------------------------------------------------

struct Lcg32 {
    state: u32,
}

impl Lcg32 {
    fn next(&mut self) -> u32 {
        self.state = self.state.wrapping_mul(1664525).wrapping_add(1013904223);
        self.state
    }
}

fn build_text(i: i64, defect: i64) -> String {
    // defect: -1 none, else 0..4. Fragment values are ready JSON text.
    let mut id_frag = i.to_string();
    let mut name_frag = format!("\"{}\"", NAMES[(i % 4) as usize]);
    let mut score_frag = ((i * 29) % 100000).to_string();
    let mut tags_frag = format!("[\"t{}\",\"x\"]", i % 10);
    let mut age_frag = (18 + (i % 60)).to_string();

    let missing_choice = if defect == 0 { i % 5 } else { -1 };
    if defect == 1 {
        match i % 3 {
            // 0 id, 1 score, 2 profile.age
            0 => id_frag = "\"bad\"".to_string(),
            1 => score_frag = "\"bad\"".to_string(),
            _ => age_frag = "\"bad\"".to_string(),
        }
    } else if defect == 2 {
        name_frag = "\"omega\"".to_string();
    } else if defect == 3 {
        if i % 2 == 0 {
            score_frag = "100001".to_string();
        } else {
            age_frag = "121".to_string();
        }
    } else if defect == 4 {
        tags_frag = "[7,\"x\"]".to_string();
    }

    let mut parts: Vec<String> = Vec::new();
    if missing_choice != 0 {
        parts.push(format!("\"id\":{}", id_frag));
    }
    if missing_choice != 1 {
        parts.push(format!("\"name\":{}", name_frag));
    }
    if missing_choice != 2 {
        parts.push(format!("\"score\":{}", score_frag));
    }
    if missing_choice != 3 {
        parts.push(format!("\"tags\":{}", tags_frag));
    }
    if missing_choice != 4 {
        parts.push(format!("\"profile\":{{\"age\":{},\"active\":true}}", age_frag));
    } else {
        parts.push("\"profile\":{\"active\":true}".to_string());
    }
    format!("{{{}}}", parts.join(","))
}

fn main() {
    let schema = schema_fields();
    let mut flat: Vec<FlatField> = Vec::new();
    flatten_into(&schema, "", &mut flat);

    let mut counts = [0i64; 6];
    let mut rng = Lcg32 { state: 305419896 };
    for i in 0..DOCS {
        let mut defect: i64 = -1;
        if rng.next() % 100 < 12 {
            defect = (rng.next() % 5) as i64;
        }
        let text = build_text(i, defect);
        let doc = Parser::new(&text).parse();
        counts[classify(&doc, &flat)] += 1;
    }
    println!(
        "{},{},{},{},{},{}",
        counts[0], counts[1], counts[2], counts[3], counts[4], counts[5]
    );
}
