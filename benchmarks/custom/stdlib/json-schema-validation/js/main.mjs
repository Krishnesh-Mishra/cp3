// json-schema-validation (js entry) -- generate DOCS JSON texts, parse each
// with JSON.parse, and validate the resulting plain object against a
// schema-as-data structure defined below. Prints six comma-joined counts:
// valid,missing,type,enum,range,item.
//
// Run:   node main.mjs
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

const DOCS = 40000;
const NAMES = ["alpha", "beta", "gamma", "delta"];

// Schema as data: field order is the check order within each class.
const SCHEMA_FIELDS = [
  { name: "id", type: "integer", required: true, min: 0, max: 1000000 },
  { name: "name", type: "string", required: true, enum: NAMES },
  { name: "score", type: "integer", required: true, min: 0, max: 100000 },
  { name: "tags", type: "array", required: true, item: "string" },
  { name: "profile", type: "object", required: true, fields: [
    { name: "age", type: "integer", required: true, min: 0, max: 120 },
    { name: "active", type: "boolean", required: true },
  ] },
];

function flatten(fields, prefix, out) {
  for (const spec of fields) {
    const path = prefix + spec.name;
    out.push([path, spec]);
    if (spec.fields) flatten(spec.fields, path + ".", out);
  }
  return out;
}

const FLAT = flatten(SCHEMA_FIELDS, "", []);
const MISSING = {};
const SKIP = {};

function isObject(value) {
  return typeof value === "object" && value !== null && !Array.isArray(value);
}

function lookup(doc, path) {
  const parts = path.split(".");
  let cur = doc;
  for (let k = 0; k < parts.length - 1; k++) {
    if (!isObject(cur) || !(parts[k] in cur)) return SKIP;
    cur = cur[parts[k]];
  }
  if (!isObject(cur)) return SKIP;
  if (!(parts[parts.length - 1] in cur)) return MISSING;
  return cur[parts[parts.length - 1]];
}

function typeMatches(value, typeName) {
  if (typeName === "integer") return Number.isInteger(value);
  if (typeName === "string") return typeof value === "string";
  if (typeName === "boolean") return typeof value === "boolean";
  if (typeName === "array") return Array.isArray(value);
  if (typeName === "object") return isObject(value);
  return false;
}

function classify(doc) {
  // 1: missing, in flattened field order.
  for (const [path, spec] of FLAT) {
    if (spec.required && lookup(doc, path) === MISSING) return 1;
  }
  // 2: type, in the same field order.
  for (const [path, spec] of FLAT) {
    const value = lookup(doc, path);
    if (value === MISSING || value === SKIP) continue;
    if (!typeMatches(value, spec.type)) return 2;
  }
  // 3: enum.
  for (const [path, spec] of FLAT) {
    if (spec.enum) {
      const value = lookup(doc, path);
      if (value !== MISSING && value !== SKIP && !spec.enum.includes(value)) return 3;
    }
  }
  // 4: range.
  for (const [path, spec] of FLAT) {
    if (spec.min !== undefined) {
      const value = lookup(doc, path);
      if (value !== MISSING && value !== SKIP) {
        if (value < spec.min || value > spec.max) return 4;
      }
    }
  }
  // 5: item-type.
  for (const [path, spec] of FLAT) {
    if (spec.item) {
      const value = lookup(doc, path);
      if (value !== MISSING && value !== SKIP) {
        for (const element of value) {
          if (!typeMatches(element, spec.item)) return 5;
        }
      }
    }
  }
  return 0;
}

let lcgState = 305419896;
function lcgNext() {
  lcgState = (Math.imul(lcgState, 1664525) + 1013904223) >>> 0;
  return lcgState;
}

function buildText(i, defect) {
  // defect: -1 none, else 0..4. Fragment values are ready JSON text.
  let idFrag = String(i);
  let nameFrag = '"' + NAMES[i % 4] + '"';
  let scoreFrag = String((i * 29) % 100000);
  let tagsFrag = '["t' + (i % 10) + '","x"]';
  let ageFrag = String(18 + (i % 60));

  const missingChoice = defect === 0 ? i % 5 : -1;
  if (defect === 1) {
    const choice = i % 3; // 0 id, 1 score, 2 profile.age
    if (choice === 0) idFrag = '"bad"';
    else if (choice === 1) scoreFrag = '"bad"';
    else ageFrag = '"bad"';
  } else if (defect === 2) {
    nameFrag = '"omega"';
  } else if (defect === 3) {
    if (i % 2 === 0) scoreFrag = "100001";
    else ageFrag = "121";
  } else if (defect === 4) {
    tagsFrag = '[7,"x"]';
  }

  const parts = [];
  if (missingChoice !== 0) parts.push('"id":' + idFrag);
  if (missingChoice !== 1) parts.push('"name":' + nameFrag);
  if (missingChoice !== 2) parts.push('"score":' + scoreFrag);
  if (missingChoice !== 3) parts.push('"tags":' + tagsFrag);
  if (missingChoice !== 4) {
    parts.push('"profile":{"age":' + ageFrag + ',"active":true}');
  } else {
    parts.push('"profile":{"active":true}');
  }
  return "{" + parts.join(",") + "}";
}

const counts = [0, 0, 0, 0, 0, 0];
for (let i = 0; i < DOCS; i++) {
  let defect = -1;
  if (lcgNext() % 100 < 12) defect = lcgNext() % 5;
  const doc = JSON.parse(buildText(i, defect));
  counts[classify(doc)] += 1;
}
console.log(counts.join(","));
