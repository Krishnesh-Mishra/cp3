import { readFileSync } from "node:fs";

const text = readFileSync("sample.json", "utf8");
console.log(JSON.stringify(JSON.parse(text)));
