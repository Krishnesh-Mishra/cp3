"""Rich documentation assertions across declarations and imports."""

from support.client import (
    completion_items, diagnostics_for, file_uri, hover_value,
    item_documentation, position, write_fixture,
)

def check_rich_documentation(report, session, work):
    source = """import { compute as calculate, legacyLimit as limit, Counter } from "./docs_barrel";

/**
 * Calculate a retry delay.
 *
 * A second paragraph.
 *
 * @param {i32} [attempt=0] - Current attempt.
 * @param {i32} base - Base delay.
 * @returns {i32} The delay.
 * @throws {Error} When no retry is allowed.
 * @deprecated Use {@link calculate}.
 * @see calculate
 * @since 1.0.0
 * @example
 * ```cp3
 * const delay = computeLocal(1, 2);
 *   const preserved = delay;
 * ```
 */
function computeLocal(attempt: i32, base: i32): i32 { return attempt + base; }

/** Inline documentation. */ const inlineValue: i32 = 3;

/** This comment must stay detached. */
/* Ordinary comment. */
const ordinaryValue: i32 = 4;

const marker = "/**";
 /* Ordinary block after a string. */
const afterString: i32 = 5;

/// First paragraph of the variable.
///
/// Second paragraph of the variable.
let slashValue: i32 = 2;

/** @param {i32} mistyped Do not assign this to a different parameter. */
function mistagged(first: i32): i32 { return first; }

/** Increment a value.
 * @param {i32} input Value to increment.
 */
const increment = (input: i32): i32 => input + 1;

interface Provider {
    /** Delay before the next attempt. */
    timeout: i32;
    /**
     * Make a request.
     * @param input Request identifier.
     */
    request(input: i32): i32;
}

function useProvider(provider: Provider): i32 {
    return provider.request(7) + provider.timeout;
}

function scoped(): i32 {
    /** @deprecated Use the exported limit. */
    const local: i32 = 4;
    return local;
}

/** @par */
const editing: i32 = 0;

const here = computeLocal(1, 2);
const there = calculate(3);
const variable = limit + slashValue + inlineValue + ordinaryValue + afterString;
const wrong = mistagged(1);
const increased = increment(2);
const counter = new Counter();
const stored = counter.value;
const added = counter.add(3);
"""
    library = """/**
 * Imported calculation.
 * @param {i32} input - Imported input.
 */
export function compute(input: i32): i32 { return input; }

/**
 * Previous limit.
 * @deprecated Use the current limit.
 */
export const legacyLimit: i32 = 4;

export class Counter {
    /** Stored count. */
    value: i32 = 0;
    /**
     * Add to the count.
     * @param amount Amount to add.
     * @deprecated Use another method.
     */
    add(amount: i32): i32 { return this.value + amount; }
}
"""
    write_fixture(work, "docs_library.cp3", library)
    write_fixture(work, "docs_barrel.cp3",
                  'export { compute, legacyLimit, Counter } from "./docs_library";\n')
    uri = file_uri(write_fixture(work, "rich_docs.cp3", source))
    document = {"uri": uri}
    session.notify("textDocument/didOpen", {"textDocument": {
        "uri": uri, "languageId": "cp3", "version": 1, "text": source,
    }})

    def query(method, needle, offset):
        return session.request("textDocument/" + method, {
            "textDocument": document, "position": position(source, needle, offset),
        })

    def hover(needle, offset=1):
        return hover_value(query("hover", needle, offset))

    def signature(needle):
        offset = needle.index("(") + 1
        result = query("signatureHelp", needle, offset).get("result") or {}
        return next(iter(result.get("signatures", [])), {})

    def param_text(item, index=0):
        params = item.get("parameters", [])
        return item_documentation(params[index]) if index < len(params) else ""

    def candidate(needle, offset, name):
        items = completion_items(query("completion", needle, offset)) or []
        return next((item for item in items if item.get("label") == name), {})

    rendered = hover("here = computeLocal(1, 2);", len("here = c"))
    for fragment in (
        "Calculate a retry delay.\n\nA second paragraph.",
        "- \x60attempt\x60 - \x60i32\x60 Current attempt.",
        "**Returns**\n\n\x60i32\x60 The delay.",
        "**Throws**\n\n\x60Error\x60 When no retry is allowed.",
        "**Deprecated**",
        "**Since**\n\n1.0.0",
        "\x60\x60\x60cp3\nconst delay = computeLocal(1, 2);\n  const preserved = delay;\n\x60\x60\x60",
    ):
        report.check("JSDoc hover renders " + repr(fragment), fragment in rendered, rendered)
    report.check("JSDoc link resolves through the import to its source",
                 "[calculate](<file:" in rendered and "docs_library.cp3#L" in rendered,
                 rendered)
    report.check("JSDoc variable inline comment", "Inline documentation." in hover("inlineValue +"))
    report.check("JSDoc triple-slash preserves paragraphs",
                 "First paragraph of the variable.\n\nSecond paragraph of the variable."
                 in hover("slashValue +"))
    report.check("JSDoc preceding ordinary block prevents attachment",
                 "This comment must stay detached." not in hover("ordinaryValue +"))
    report.check("JSDoc marker inside a string does not attach a comment",
                 "Ordinary block after a string." not in hover("afterString;"))

    declared = signature("here = computeLocal(1, 2)")
    report.check("JSDoc typed optional spelling matches real parameter names",
                 param_text(declared) == "\x60i32\x60 Current attempt." and
                 param_text(declared, 1) == "\x60i32\x60 Base delay.", declared)
    imported = signature("there = calculate(3)")
    report.check("JSDoc imported alias has named parameters and parameter docs",
                 "calculate(input: i32)" in imported.get("label", "") and
                 param_text(imported) == "\x60i32\x60 Imported input.", imported)
    report.check("JSDoc mismatched parameter name stays unmatched",
                 not param_text(signature("wrong = mistagged(1)")))
    report.check("JSDoc arrow signature uses its variable's docs",
                 param_text(signature("increased = increment(2)")) == "\x60i32\x60 Value to increment.")
    report.check("JSDoc interface properties show their own docs",
                 "Delay before the next attempt." in hover("provider.timeout", len("provider.t")))
    report.check("JSDoc interface method signature carries parameter docs",
                 param_text(signature("provider.request(7)")) == "Request identifier.")

    var = candidate("variable = limit", len("variable = "), "limit")
    report.check("JSDoc imported variable completion carries deprecation metadata",
                 var.get("tags") == [1] and "Previous limit." in item_documentation(var), var)
    local = candidate("return local;", len("return lo"), "local")
    report.check("JSDoc scoped variable completion carries deprecation metadata",
                 local.get("tags") == [1] and "Use the exported limit." in item_documentation(local),
                 local)
    tag = candidate("@par */", len("@par"), "@param")
    report.check("JSDoc tag completion comes from the language server",
                 tag.get("insertText") == "param ", tag)
    member = candidate("provider.timeout", len("provider."), "timeout")
    report.check("JSDoc interface member completion carries documentation",
                 "Delay before the next attempt." in item_documentation(member), member)
    report.check("JSDoc imported class field carries its documentation",
                 "Stored count." in hover("counter.value", len("counter.v")))
    report.check("JSDoc imported method signature carries its parameter docs",
                 param_text(signature("counter.add(3)")) == "Amount to add.")
    imported_member = candidate("counter.value", len("counter."), "add")
    report.check("JSDoc imported deprecated method completion carries its documentation",
                 imported_member.get("tags") == [1] and
                 "Add to the count." in item_documentation(imported_member), imported_member)
    hints = [
        entry for entry in diagnostics_for(session, uri) or []
        if entry.get("severity") == 4 and entry.get("tags") == [2]
    ]
    report.check("JSDoc deprecation is an editor hint at use sites",
                 sorted(hint["message"] for hint in hints) ==
                 ["add is deprecated.", "computeLocal is deprecated.",
                  "limit is deprecated.", "local is deprecated."],
                 hints)
    session.notify("textDocument/didClose", {"textDocument": document})
