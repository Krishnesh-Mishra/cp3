// json-schema-validation (java entry) -- generate DOCS JSON texts, parse each
// with a small hand-rolled dynamic parser (Java's standard library has no
// JSON parser; the parser below follows the json-parse-large Java precedent
// and is copied into this entry only), and validate the resulting
// Map/List/scalar tree against a schema-as-data structure. Prints six
// comma-joined counts: valid,missing,type,enum,range,item.
//
// Build:  javac -d . Main.java
// Run:    java Main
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

import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

public class Main {
    private static final int DOCS = 40_000;
    private static final String[] NAMES = {"alpha", "beta", "gamma", "delta"};

    // FieldSpec is one schema-as-data field. Field order is the check order
    // within each failure class.
    private static final class FieldSpec {
        String name;
        String type;
        boolean required;
        boolean hasRange;
        long min;
        long max;
        List<String> enumValues;
        String item;
        List<FieldSpec> fields;

        FieldSpec(String name, String type) {
            this.name = name;
            this.type = type;
            this.required = true;
        }
    }

    private static FieldSpec intField(String name, long min, long max) {
        FieldSpec f = new FieldSpec(name, "integer");
        f.hasRange = true;
        f.min = min;
        f.max = max;
        return f;
    }

    private static List<FieldSpec> schemaFields() {
        List<FieldSpec> fields = new ArrayList<>();
        fields.add(intField("id", 0, 1_000_000));
        FieldSpec name = new FieldSpec("name", "string");
        name.enumValues = List.of(NAMES);
        fields.add(name);
        fields.add(intField("score", 0, 100_000));
        FieldSpec tags = new FieldSpec("tags", "array");
        tags.item = "string";
        fields.add(tags);
        FieldSpec profile = new FieldSpec("profile", "object");
        profile.fields = new ArrayList<>();
        profile.fields.add(intField("age", 0, 120));
        profile.fields.add(new FieldSpec("active", "boolean"));
        fields.add(profile);
        return fields;
    }

    // Copy-adapted from the json-parse-large Java precedent parser: a minimal
    // recursive-descent parser producing Map/List/String/Boolean/Long/Double/
    // null. Integer tokens become Long, tokens with a fraction or exponent
    // become Double.
    private static final class JsonParser {
        private final String text;
        private int pos;

        JsonParser(String text) {
            this.text = text;
        }

        Object parse() {
            Object value = parseValue();
            skipWhitespace();
            if (pos != text.length()) {
                throw new IllegalArgumentException("trailing JSON data");
            }
            return value;
        }

        private Object parseValue() {
            skipWhitespace();
            char c = text.charAt(pos);
            switch (c) {
                case '{':
                    return parseObject();
                case '[':
                    return parseArray();
                case '"':
                    return parseString();
                case 't':
                    expect("true");
                    return Boolean.TRUE;
                case 'f':
                    expect("false");
                    return Boolean.FALSE;
                case 'n':
                    expect("null");
                    return null;
                default:
                    return parseNumber();
            }
        }

        private Map<String, Object> parseObject() {
            Map<String, Object> object = new LinkedHashMap<>();
            pos++; // '{'
            skipWhitespace();
            if (text.charAt(pos) == '}') {
                pos++;
                return object;
            }
            while (true) {
                skipWhitespace();
                String key = parseString();
                skipWhitespace();
                if (text.charAt(pos) != ':') {
                    throw new IllegalArgumentException("expected ':'");
                }
                pos++;
                object.put(key, parseValue());
                skipWhitespace();
                char next = text.charAt(pos++);
                if (next == '}') {
                    return object;
                }
                if (next != ',') {
                    throw new IllegalArgumentException("expected ',' or '}'");
                }
            }
        }

        private List<Object> parseArray() {
            List<Object> array = new ArrayList<>();
            pos++; // '['
            skipWhitespace();
            if (text.charAt(pos) == ']') {
                pos++;
                return array;
            }
            while (true) {
                array.add(parseValue());
                skipWhitespace();
                char next = text.charAt(pos++);
                if (next == ']') {
                    return array;
                }
                if (next != ',') {
                    throw new IllegalArgumentException("expected ',' or ']'");
                }
            }
        }

        private String parseString() {
            if (text.charAt(pos) != '"') {
                throw new IllegalArgumentException("expected string");
            }
            pos++;
            StringBuilder out = new StringBuilder();
            while (true) {
                char c = text.charAt(pos++);
                if (c == '"') {
                    return out.toString();
                }
                if (c != '\\') {
                    out.append(c);
                    continue;
                }
                char escape = text.charAt(pos++);
                switch (escape) {
                    case '"':
                        out.append('"');
                        break;
                    case '\\':
                        out.append('\\');
                        break;
                    case '/':
                        out.append('/');
                        break;
                    case 'b':
                        out.append('\b');
                        break;
                    case 'f':
                        out.append('\f');
                        break;
                    case 'n':
                        out.append('\n');
                        break;
                    case 'r':
                        out.append('\r');
                        break;
                    case 't':
                        out.append('\t');
                        break;
                    case 'u':
                        out.append((char) Integer.parseInt(
                                text.substring(pos, pos + 4), 16));
                        pos += 4;
                        break;
                    default:
                        throw new IllegalArgumentException("bad escape");
                }
            }
        }

        private Object parseNumber() {
            int start = pos;
            boolean floating = false;
            while (pos < text.length()) {
                char c = text.charAt(pos);
                if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.'
                        || c == 'e' || c == 'E') {
                    if (c == '.' || c == 'e' || c == 'E') {
                        floating = true;
                    }
                    pos++;
                } else {
                    break;
                }
            }
            String token = text.substring(start, pos);
            return floating ? (Object) Double.valueOf(token) : (Object) Long.valueOf(token);
        }

        private void expect(String literal) {
            if (!text.startsWith(literal, pos)) {
                throw new IllegalArgumentException("expected " + literal);
            }
            pos += literal.length();
        }

        private void skipWhitespace() {
            while (pos < text.length()) {
                char c = text.charAt(pos);
                if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                    pos++;
                } else {
                    break;
                }
            }
        }
    }

    private static final class FlatField {
        final String path;
        final FieldSpec spec;

        FlatField(String path, FieldSpec spec) {
            this.path = path;
            this.spec = spec;
        }
    }

    private static final List<FlatField> FLAT = flatten(schemaFields(), "");

    private static List<FlatField> flatten(List<FieldSpec> fields, String prefix) {
        List<FlatField> out = new ArrayList<>();
        for (FieldSpec spec : fields) {
            String path = prefix + spec.name;
            out.add(new FlatField(path, spec));
            if (spec.fields != null) {
                out.addAll(flatten(spec.fields, path + "."));
            }
        }
        return out;
    }

    private static final Object MISSING = new Object();
    private static final Object SKIP = new Object();

    @SuppressWarnings("unchecked")
    private static Object lookup(Object doc, String path) {
        String[] parts = path.split("\\.");
        Object cur = doc;
        for (int k = 0; k < parts.length - 1; k++) {
            if (!(cur instanceof Map)) {
                return SKIP;
            }
            Map<String, Object> obj = (Map<String, Object>) cur;
            if (!obj.containsKey(parts[k])) {
                return SKIP;
            }
            cur = obj.get(parts[k]);
        }
        if (!(cur instanceof Map)) {
            return SKIP;
        }
        Map<String, Object> obj = (Map<String, Object>) cur;
        if (!obj.containsKey(parts[parts.length - 1])) {
            return MISSING;
        }
        return obj.get(parts[parts.length - 1]);
    }

    private static boolean typeMatches(Object value, String typeName) {
        switch (typeName) {
            case "integer":
                if (value instanceof Long) {
                    return true;
                }
                if (value instanceof Double) {
                    double d = (Double) value;
                    return d == Math.rint(d);
                }
                return false;
            case "string":
                return value instanceof String;
            case "boolean":
                return value instanceof Boolean;
            case "array":
                return value instanceof List;
            case "object":
                return value instanceof Map;
            default:
                return false;
        }
    }

    private static long asLong(Object value) {
        if (value instanceof Long) {
            return (Long) value;
        }
        return ((Double) value).longValue();
    }

    @SuppressWarnings("unchecked")
    private static int classify(Object doc) {
        // 1: missing, in flattened field order.
        for (FlatField f : FLAT) {
            if (f.spec.required && lookup(doc, f.path) == MISSING) {
                return 1;
            }
        }
        // 2: type, in the same field order.
        for (FlatField f : FLAT) {
            Object value = lookup(doc, f.path);
            if (value == MISSING || value == SKIP) {
                continue;
            }
            if (!typeMatches(value, f.spec.type)) {
                return 2;
            }
        }
        // 3: enum.
        for (FlatField f : FLAT) {
            if (f.spec.enumValues != null) {
                Object value = lookup(doc, f.path);
                if (value != MISSING && value != SKIP
                        && !f.spec.enumValues.contains(value)) {
                    return 3;
                }
            }
        }
        // 4: range.
        for (FlatField f : FLAT) {
            if (f.spec.hasRange) {
                Object value = lookup(doc, f.path);
                if (value != MISSING && value != SKIP) {
                    long n = asLong(value);
                    if (n < f.spec.min || n > f.spec.max) {
                        return 4;
                    }
                }
            }
        }
        // 5: item-type.
        for (FlatField f : FLAT) {
            if (f.spec.item != null) {
                Object value = lookup(doc, f.path);
                if (value != MISSING && value != SKIP) {
                    for (Object element : (List<Object>) value) {
                        if (!typeMatches(element, f.spec.item)) {
                            return 5;
                        }
                    }
                }
            }
        }
        return 0;
    }

    private static final class Lcg32 {
        private long state;

        Lcg32(long seed) {
            state = seed & 0xFFFFFFFFL;
        }

        long next() {
            state = (state * 1664525L + 1013904223L) & 0xFFFFFFFFL;
            return state;
        }
    }

    private static String buildText(int i, int defect) {
        // defect: -1 none, else 0..4. Fragment values are ready JSON text.
        String idFrag = Integer.toString(i);
        String nameFrag = "\"" + NAMES[i % 4] + "\"";
        String scoreFrag = Integer.toString((i * 29) % 100000);
        String tagsFrag = "[\"t" + (i % 10) + "\",\"x\"]";
        String ageFrag = Integer.toString(18 + (i % 60));

        int missingChoice = defect == 0 ? i % 5 : -1;
        if (defect == 1) {
            switch (i % 3) { // 0 id, 1 score, 2 profile.age
                case 0:
                    idFrag = "\"bad\"";
                    break;
                case 1:
                    scoreFrag = "\"bad\"";
                    break;
                default:
                    ageFrag = "\"bad\"";
                    break;
            }
        } else if (defect == 2) {
            nameFrag = "\"omega\"";
        } else if (defect == 3) {
            if (i % 2 == 0) {
                scoreFrag = "100001";
            } else {
                ageFrag = "121";
            }
        } else if (defect == 4) {
            tagsFrag = "[7,\"x\"]";
        }

        StringBuilder out = new StringBuilder(96);
        out.append('{');
        boolean first = true;
        if (missingChoice != 0) {
            out.append("\"id\":").append(idFrag);
            first = false;
        }
        if (missingChoice != 1) {
            if (!first) out.append(',');
            out.append("\"name\":").append(nameFrag);
            first = false;
        }
        if (missingChoice != 2) {
            if (!first) out.append(',');
            out.append("\"score\":").append(scoreFrag);
            first = false;
        }
        if (missingChoice != 3) {
            if (!first) out.append(',');
            out.append("\"tags\":").append(tagsFrag);
            first = false;
        }
        if (!first) out.append(',');
        if (missingChoice != 4) {
            out.append("\"profile\":{\"age\":").append(ageFrag)
                    .append(",\"active\":true}");
        } else {
            out.append("\"profile\":{\"active\":true}");
        }
        out.append('}');
        return out.toString();
    }

    public static void main(String[] args) {
        long[] counts = new long[6];
        Lcg32 rng = new Lcg32(305419896L);
        for (int i = 0; i < DOCS; i++) {
            int defect = -1;
            if (rng.next() % 100 < 12) {
                defect = (int) (rng.next() % 5);
            }
            Object doc = new JsonParser(buildText(i, defect)).parse();
            counts[classify(doc)]++;
        }
        System.out.println(counts[0] + "," + counts[1] + "," + counts[2]
                + "," + counts[3] + "," + counts[4] + "," + counts[5]);
    }
}
