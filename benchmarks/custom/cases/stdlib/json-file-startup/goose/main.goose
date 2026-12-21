import std;
import json;
import os;

recursive fn write_children(out: u8[>..]&, child: json::Node?, object: bool) {
    var current = child;
    while current {
        if object { json::format_key(out, current.key); }
        write_value(out, current);
        current .= current.next;
        if current { out.push(','); }
    }
}

recursive fn write_value(out: u8[>..]&, node: json::Node&) {
    match node.val {
        Null => { out.append("null"); },
        Bool x => { json::format_bool(out, x.v); },
        Int x => { json::format_int(out, x.v); },
        Num x => { json::format_number(out, x.v); },
        Str x => { json::format_string(out, x.s); },
        Arr => {
            out.push('[');
            write_children(out, node.first, false);
            out.push(']');
        },
        Obj => {
            out.push('{');
            write_children(out, node.first, true);
            out.push('}');
        },
    }
}

fn main() {
    var text: u8[>..] = [];
    if !read_file("sample.json", text) {
        write_stderr("Cannot read sample.json\n");
        return;
    }
    var nodes: json::Node[>..] = [];
    var decoded: u8[>..] = [];
    let root, error = json::parse(text[..], nodes, decoded);
    guard root else {
        write_stderr(error[..]);
        return;
    }
    var output: u8[>..] = [];
    write_value(output, root);
    output.push(10);
    write_stdout(output[..]);
    flush_stdout();
}
