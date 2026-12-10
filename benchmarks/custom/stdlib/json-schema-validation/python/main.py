"""json-schema-validation (python entry) -- generate DOCS JSON texts, parse
each with json.loads, and validate the resulting plain dict against a
schema-as-data structure defined below. Prints six comma-joined counts:
valid,missing,type,enum,range,item.

Run:   python main.py
Expected output: 35232,937,923,994,966,948 (see the task README).

Generation (identical in every language): doc i (0 <= i < 40000) is
{"id":i,"name":NAMES[i%4],"score":(i*29)%100000,"tags":["t"+(i%10),"x"],
"profile":{"age":18+(i%60),"active":true}}, built as JSON text. A separate
LCG32 (seed 305419896, a=1664525, c=1013904223, mod 2^32) advances once per
doc: if next()%100 < 12 the doc is defective and a second draw picks the
class next()%5 (0 missing, 1 type, 2 enum, 3 range, 4 item-type), with the
exact injection rules in the README. The validator checks in the global
class order missing -> type -> enum -> range -> item-type and counts only
the first failure per doc.
"""

import json

DOCS = 40000
NAMES = ["alpha", "beta", "gamma", "delta"]

# Schema as data: field order is the check order within each class.
SCHEMA_FIELDS = [
    {"name": "id", "type": "integer", "required": True, "min": 0, "max": 1000000},
    {"name": "name", "type": "string", "required": True, "enum": NAMES},
    {"name": "score", "type": "integer", "required": True, "min": 0, "max": 100000},
    {"name": "tags", "type": "array", "required": True, "item": "string"},
    {"name": "profile", "type": "object", "required": True, "fields": [
        {"name": "age", "type": "integer", "required": True, "min": 0, "max": 120},
        {"name": "active", "type": "boolean", "required": True},
    ]},
]


def flatten(fields, prefix=""):
    flat = []
    for spec in fields:
        path = prefix + spec["name"]
        flat.append((path, spec))
        if "fields" in spec:
            flat.extend(flatten(spec["fields"], path + "."))
    return flat


FLAT = flatten(SCHEMA_FIELDS)

MISSING = object()
SKIP = object()


def lookup(doc, path):
    parts = path.split(".")
    cur = doc
    for part in parts[:-1]:
        if not isinstance(cur, dict) or part not in cur:
            return SKIP
        cur = cur[part]
    if not isinstance(cur, dict):
        return SKIP
    if parts[-1] not in cur:
        return MISSING
    return cur[parts[-1]]


def type_matches(value, type_name):
    if type_name == "integer":
        return type(value) is int
    if type_name == "string":
        return type(value) is str
    if type_name == "boolean":
        return type(value) is bool
    if type_name == "array":
        return type(value) is list
    if type_name == "object":
        return type(value) is dict
    return False


def classify(doc):
    # 1: missing, in flattened field order.
    for path, spec in FLAT:
        if spec.get("required"):
            if lookup(doc, path) is MISSING:
                return 1
    # 2: type, in the same field order.
    for path, spec in FLAT:
        value = lookup(doc, path)
        if value is MISSING or value is SKIP:
            continue
        if not type_matches(value, spec["type"]):
            return 2
    # 3: enum.
    for path, spec in FLAT:
        if "enum" in spec:
            value = lookup(doc, path)
            if value is not MISSING and value is not SKIP and value not in spec["enum"]:
                return 3
    # 4: range.
    for path, spec in FLAT:
        if "min" in spec:
            value = lookup(doc, path)
            if value is not MISSING and value is not SKIP:
                if value < spec["min"] or value > spec["max"]:
                    return 4
    # 5: item-type.
    for path, spec in FLAT:
        if "item" in spec:
            value = lookup(doc, path)
            if value is not MISSING and value is not SKIP:
                for element in value:
                    if not type_matches(element, spec["item"]):
                        return 5
    return 0


class Lcg32:
    def __init__(self, seed):
        self.state = seed & 0xFFFFFFFF

    def next(self):
        self.state = (self.state * 1664525 + 1013904223) & 0xFFFFFFFF
        return self.state


def build_text(i, defect):
    # defect: -1 none, else 0..4. Fragment values are ready JSON text.
    id_frag = str(i)
    name_frag = '"' + NAMES[i % 4] + '"'
    score_frag = str((i * 29) % 100000)
    tags_frag = '["t' + str(i % 10) + '","x"]'
    age_frag = str(18 + (i % 60))

    missing_choice = i % 5 if defect == 0 else -1
    if defect == 1:
        choice = i % 3  # 0 id, 1 score, 2 profile.age
        if choice == 0:
            id_frag = '"bad"'
        elif choice == 1:
            score_frag = '"bad"'
        else:
            age_frag = '"bad"'
    elif defect == 2:
        name_frag = '"omega"'
    elif defect == 3:
        if i % 2 == 0:
            score_frag = "100001"
        else:
            age_frag = "121"
    elif defect == 4:
        tags_frag = '[7,"x"]'

    parts = []
    if missing_choice != 0:
        parts.append('"id":' + id_frag)
    if missing_choice != 1:
        parts.append('"name":' + name_frag)
    if missing_choice != 2:
        parts.append('"score":' + score_frag)
    if missing_choice != 3:
        parts.append('"tags":' + tags_frag)
    if missing_choice != 4:
        parts.append('"profile":{"age":' + age_frag + ',"active":true}')
    else:
        parts.append('"profile":{"active":true}')
    return "{" + ",".join(parts) + "}"


def main():
    counts = [0, 0, 0, 0, 0, 0]
    rng = Lcg32(305419896)
    for i in range(DOCS):
        defect = -1
        if rng.next() % 100 < 12:
            defect = rng.next() % 5
        doc = json.loads(build_text(i, defect))
        counts[classify(doc)] += 1
    print(",".join(str(c) for c in counts))


if __name__ == "__main__":
    main()
