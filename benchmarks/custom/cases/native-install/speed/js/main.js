import { dlopen, ptr } from "bun:ffi";

const { symbols: { scalar, label, names, point, write_byte, response, now_ms } } = dlopen(process.argv[2], {
    scalar: { args: ["i32"], returns: "i32" },
    label: { args: ["i32", "ptr"], returns: "i32" },
    names: { args: ["i32", "ptr", "usize"], returns: "i32" },
    point: { args: ["i32", "ptr"], returns: "i32" },
    write_byte: { args: ["i32", "ptr", "usize"], returns: "i32" },
    response: { args: ["i32"], returns: "cstring" },
    now_ms: { args: [], returns: "f64" },
});

function run(n) {
    const text = Buffer.from("abcdefghijklmnopqrstuvwxyz0123456789\0");
    const p = new Int32Array([7, 19]);
    const strings = ["red", "green", "blue", "yellow"].map(s => Buffer.from(s + "\0"));
    const items = BigUint64Array.from(strings, s => BigInt(ptr(s)));
    const data = Buffer.alloc(32);
    let sum = 0;
    let start = now_ms();
    for (let i = 0; i < n; i++) sum += scalar(i);
    console.log("scalar", sum, now_ms() - start);

    sum = 0;
    start = now_ms();
    for (let i = 0; i < n; i++) sum += label(i, text);
    console.log("label", sum, now_ms() - start);

    sum = 0;
    start = now_ms();
    for (let i = 0; i < n; i++) sum += names(i, items, 4);
    console.log("names", sum, now_ms() - start);
    // Hold all four buffers live until the pointer table's last use.
    if (strings.some((s, i) => BigInt(ptr(s)) !== items[i])) throw Error("moved buffer");

    sum = 0;
    start = now_ms();
    for (let i = 0; i < n; i++) sum += point(i, p);
    console.log("point", sum, now_ms() - start);

    sum = 0;
    start = now_ms();
    for (let i = 0; i < n; i++) sum += write_byte(i, data, 32);
    console.log("write_byte", sum, now_ms() - start);

    sum = 0;
    start = now_ms();
    for (let i = 0; i < n; i++) sum += response(i).length;
    console.log("response", sum, now_ms() - start);
}

run(16384);
run(524288);
