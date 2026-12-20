import { dlopen } from "bun:ffi";

const shapes = await Bun.file(process.argv[3]).json();
const rejected = {};
for (const [name, [returns, ...args]] of Object.entries(shapes)) {
    try {
        const lib = dlopen(process.argv[2], { [name]: { returns, args } });
        if (typeof lib.symbols[name] !== "function") throw Error("missing binding");
        lib.close();
    } catch (error) {
        rejected[name] = String(error);
    }
}
console.log(JSON.stringify(rejected));
