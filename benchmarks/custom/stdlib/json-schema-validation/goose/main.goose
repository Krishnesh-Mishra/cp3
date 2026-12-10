// json-schema-validation (goose entry) -- generate DOCS JSON texts, parse
// each with the vendored goose stdlib JSON document parser (json::parse
// into a Node pool, then json::member / json::as_i64 / json::as_string /
// json::as_bool over the tree), and validate against a schema-as-data
// table defined below. Prints six comma-joined counts:
// valid,missing,type,enum,range,item.
//
// Build:  goose build -o json-schema-validation.exe main.goose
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
import std;
import json;
import os;

let DOCS = 40000;

// Schema as data, flattened in check order:
//   0 id, 1 name, 2 score, 3 tags, 4 profile, 5 profile.age, 6 profile.active
// Fields 5 and 6 resolve through the profile member.
var f_names: const u8[:][>..] = [];
var f_types: const u8[:][>..] = [];
var f_min: i64[>..] = [];
var f_max: i64[>..] = [];
var f_has_range: bool[>..] = [];

fn init_schema() {
    f_names.push("id");        f_types.push("integer"); f_min.push(0); f_max.push(1000000); f_has_range.push(true);
    f_names.push("name");      f_types.push("string");  f_min.push(0); f_max.push(0);       f_has_range.push(false);
    f_names.push("score");     f_types.push("integer"); f_min.push(0); f_max.push(100000);  f_has_range.push(true);
    f_names.push("tags");      f_types.push("array");   f_min.push(0); f_max.push(0);       f_has_range.push(false);
    f_names.push("profile");   f_types.push("object");  f_min.push(0); f_max.push(0);       f_has_range.push(false);
    f_names.push("age");       f_types.push("integer"); f_min.push(0); f_max.push(120);     f_has_range.push(true);
    f_names.push("active");    f_types.push("boolean"); f_min.push(0); f_max.push(0);       f_has_range.push(false);
}

// The node for flattened field k, or null when it (or its parent) is absent.
fn lookup_flat(root: json::Node?, k: i64) -> json::Node? {
    if k < 5 {
        return json::member(root, f_names[k]);
    }
    return json::member(json::member(root, "profile"), f_names[k]);
}

fn is_object(n: json::Node?) -> bool {
    guard n else { return false; }
    match n.val {
        Obj => { return true; },
        _ => { return false; },
    }
}

fn is_array(n: json::Node?) -> bool {
    guard n else { return false; }
    match n.val {
        Arr => { return true; },
        _ => { return false; },
    }
}

fn type_matches(n: json::Node?, type_name: const u8[:]) -> bool {
    if type_name == "integer" {
        let _, ok = json::as_i64(n);
        return ok;
    }
    if type_name == "string" {
        let _, ok = json::as_string(n);
        return ok;
    }
    if type_name == "boolean" {
        let _, ok = json::as_bool(n);
        return ok;
    }
    if type_name == "array" {
        return is_array(n);
    }
    if type_name == "object" {
        return is_object(n);
    }
    return false;
}

fn classify(root: json::Node?) -> i64 {
    // 1: missing, in flattened field order.
    for k in 7 {
        let n = lookup_flat(root, k);
        if n == null { return 1; }
    }
    // 2: type, in the same field order.
    for k in 7 {
        let n = lookup_flat(root, k);
        if n == null { continue; }
        if !type_matches(n, f_types[k]) { return 2; }
    }
    // 3: enum (name, field 1, against the allowed names).
    {
        let s, ok = json::as_string(lookup_flat(root, 1));
        if ok {
            if s != "alpha" && s != "beta" && s != "gamma" && s != "delta" {
                return 3;
            }
        }
    }
    // 4: range.
    for k in 7 {
        if f_has_range[k] {
            let v, ok = json::as_i64(lookup_flat(root, k));
            if ok && (v < f_min[k] || v > f_max[k]) { return 4; }
        }
    }
    // 5: item-type (tags items must be strings).
    {
        let tags = lookup_flat(root, 3);
        if tags {
            var c = tags.first;
            while c {
                match c.val {
                    Str => {},
                    _ => { return 5; },
                }
                c .= c.next;
            }
        }
    }
    return 0;
}

fn clear_bytes(b: u8[>..]&) {
    while b.len > 0 { b.pop(); }
}

var g_state: i64 = 305419896;

fn lcg_next() -> i64 {
    g_state = (g_state * 1664525 + 1013904223) % 4294967296;
    return g_state;
}

fn build_text(text: u8[>..]&, i: i64, defect: i64) {
    clear_bytes(text);
    // Fragment values are ready JSON text, as in every other entry.
    var id_is_bad = false;
    var score_is_bad = false;
    var age_is_bad = false;
    var name_omega = false;
    var range_score = false;
    var range_age = false;
    var tags_bad_item = false;
    let missing_choice = if defect == 0 { i % 5 } else { -1 };
    if defect == 1 {
        // 0 id, 1 score, 2 profile.age
        if i % 3 == 0 { id_is_bad = true; }
        else if i % 3 == 1 { score_is_bad = true; }
        else { age_is_bad = true; }
    } else if defect == 2 {
        name_omega = true;
    } else if defect == 3 {
        if i % 2 == 0 { range_score = true; } else { range_age = true; }
    } else if defect == 4 {
        tags_bad_item = true;
    }

    text.push('{');
    var first = true;
    if missing_choice != 0 {
        text.append("\"id\":");
        if id_is_bad { text.append("\"bad\""); } else { format(text, i); }
        first = false;
    }
    if missing_choice != 1 {
        if !first { text.push(','); }
        text.append("\"name\":\"");
        if name_omega {
            text.append("omega");
        } else if i % 4 == 0 {
            text.append("alpha");
        } else if i % 4 == 1 {
            text.append("beta");
        } else if i % 4 == 2 {
            text.append("gamma");
        } else {
            text.append("delta");
        }
        text.append("\"");
        first = false;
    }
    if missing_choice != 2 {
        if !first { text.push(','); }
        text.append("\"score\":");
        if score_is_bad { text.append("\"bad\""); }
        else if range_score { text.append("100001"); }
        else { format(text, (i * 29) % 100000); }
        first = false;
    }
    if missing_choice != 3 {
        if !first { text.push(','); }
        text.append("\"tags\":[");
        if tags_bad_item { text.append("7"); }
        else {
            text.append("\"t");
            format(text, i % 10);
            text.append("\"");
        }
        text.append(",\"x\"]");
        first = false;
    }
    if !first { text.push(','); }
    text.append("\"profile\":{");
    if missing_choice != 4 {
        text.append("\"age\":");
        if age_is_bad { text.append("\"bad\""); }
        else if range_age { text.append("121"); }
        else { format(text, 18 + (i % 60)); }
        text.append(",\"active\":true}");
    } else {
        text.append("\"active\":true}");
    }
    text.push('}');
}

fn main() {
    init_schema();
    var counts: i64[6] = [0, 0, 0, 0, 0, 0];

    for i in DOCS {
        var defect: i64 = -1;
        if lcg_next() % 100 < 12 {
            defect = lcg_next() % 5;
        }
        // Fresh buffers per doc: the parse pool holds views into text, so
        // text must not shrink while a pool built from it is in scope.
        var text: u8[>..] = [];
        var pool: json::Node[>..] = [];
        var decoded: u8[>..] = [];
        build_text(text, i, defect);
        let root, err = json::parse(text[..], pool, decoded);
        if err.len > 0 {
            // Generated texts are always valid JSON; surface the message.
            var eout: u8[>..] = [];
            eout.append(err[..]);
            eout.push(10);
            write_stderr(eout[..]);
            return;
        }
        counts[classify(root)] += 1;
    }

    var out: u8[>..] = [];
    for k in 6 {
        if k > 0 { out.push(44); }
        format(out, counts[k]);
    }
    out.push(10);
    write_stdout(out[..]);
    flush_stdout();
}
