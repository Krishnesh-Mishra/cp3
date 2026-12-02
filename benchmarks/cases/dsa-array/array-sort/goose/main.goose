import std;
import os;

thread_fn sort_left() {
    var left = qget<i32[>..]>();
    stable_sort(left[..]);
    qput(left);
}

fn make_values() -> i32[>..] {
    var words: const u8[:][5] = ["India", "is", "a", "Great", "Country"];
    var text: u8[>..] = [];
    var a = 0;
    var b = 1;
    for i in 12000 {
        var j = words.len - 1;
        while j > 0 {
            let next = (a + b) % 60;
            a = b;
            b = next;
            let k = a % (j + 1);
            let word = words[j];
            words[j] = words[k];
            words[k] = word;
            j--;
        }
        if i != 0 { text.push(32); }
        join(text, words[..], " ");
    }
    var values: i32[>..] = [];
    for code in text {
        if code != 32 {
            let lower = if code >= 65 && code <= 90 { code + 32 } else { code };
            values.push(lower as i32 - 96);
        }
    }
    return values;
}

fn checksum(values: i32[:]) -> i32 {
    var hash: i32 = 0;
    for value in values { hash = (hash * 31 + value) % 65521; }
    return hash;
}

fn parallel_checksum(values: i32[:]) -> i32 {
    let middle = values.len / 2;
    var left: i32[>..] = [];
    var right: i32[>..] = [];
    for i in middle { left.push(values[i]); }
    for i in middle .. values.len { right.push(values[i]); }
    qput(left);
    let worker = thread_spawn(sort_left);
    stable_sort(right[..]);
    assert(thread_wait(worker));
    var sorted = qget<i32[>..]>();
    var merged: i32[>..] = [];
    var i = 0;
    var j = 0;
    while i < sorted.len || j < right.len {
        if j == right.len || (i < sorted.len && sorted[i] <= right[j]) {
            merged.push(sorted[i]);
            i++;
        } else {
            merged.push(right[j]);
            j++;
        }
    }
    return checksum(merged[..]);
}

fn main() {
    var values = make_values();
    let arguments = args();
    print(values.len);
    if arguments.len > 1 && arguments[1] == "parallel" {
        print(parallel_checksum(values[..]));
    } else {
        stable_sort(values[..]);
        print(checksum(values[..]));
    }
}
