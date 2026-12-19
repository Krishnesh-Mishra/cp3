// =============================================================================
// src/sema/src/support/docs.cpp - the doc-comment reader and parser.
//
// OWNERSHIP: sema module (src/sema/**). Implements detail/docs.h.
//
// A doc comment is documentation, not behaviour: this unit reads the comment
// that precedes a declaration, parses its tags and hands the result to the
// analyzer, which publishes it into `SemaResult::docs` (cp3/analysis.hpp).
// Nothing here reports a diagnostic - a comment attached to a declaration the
// compiler does not know is simply dropped, and a comment never changes what
// the compiled program does.
// =============================================================================
#include "detail/docs.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cp3 {
namespace {

bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' ||
           c == '\f';
}

std::string trim(const std::string& text) {
    std::size_t begin = 0;
    while (begin < text.size() && isSpace(text[begin])) ++begin;
    std::size_t end = text.size();
    while (end > begin && isSpace(text[end - 1])) --end;
    return text.substr(begin, end - begin);
}

// Splits on CR, LF and CRLF.
std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::string current;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\r' || c == '\n') {
            if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
            lines.push_back(current);
            current.clear();
            continue;
        }
        current.push_back(c);
    }
    lines.push_back(current);
    return lines;
}

// The offset of the first non-space byte at or before `at`.
std::size_t skipSpaceBack(std::string_view text, std::size_t at) {
    while (at > 0 && isSpace(text[at - 1])) --at;
    return at;
}

// True when only whitespace precedes `at` on its line.
bool atLineStart(std::string_view text, std::size_t at) {
    while (at > 0) {
        const char c = text[at - 1];
        if (c == '\n' || c == '\r') return true;
        if (!isSpace(c)) return false;
        --at;
    }
    return true;
}

bool onlySpace(std::string_view text) {
    return std::all_of(text.begin(), text.end(), isSpace);
}

bool wordByte(unsigned char c) {
    return std::isalnum(c) || c == '_' || c == '$' || c >= 0x80;
}

// Some declaration spans start after a modifier (e.g. "export default").
std::size_t declarationStart(std::string_view text, std::size_t start) {
    for (;;) {
        const std::size_t end = skipSpaceBack(text, start);
        std::size_t begin = end;
        while (begin > 0 && wordByte(text[begin - 1])) --begin;
        const std::string_view word = text.substr(begin, end - begin);
        if (word != "export" && word != "default" && word != "declare" &&
            word != "abstract" && word != "async" && word != "public" &&
            word != "protected" && word != "private" && word != "static" &&
            word != "readonly" && word != "override") {
            return start;
        }
        start = begin;
    }
}

std::vector<std::string> blockDocLines(std::string_view content) {
    std::vector<std::string> lines = splitLines(std::string(content));
    for (std::string& line : lines) {
        const std::size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos && line[first] == '*') {
            std::size_t skip = first + 1;
            if (skip < line.size() && line[skip] == ' ') ++skip;
            line.erase(0, skip);
        }
    }
    if (!lines.empty()) lines.front() = trim(lines.front());
    return lines;
}

// Read a brace-delimited type, including nested record types and quoted keys.
std::string takeType(std::string& text) {
    if (text.empty() || text.front() != '{') return {};
    int depth = 0;
    char quote = '\0';
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (quote != '\0') {
            if (c == '\\' && i + 1 < text.size()) ++i;
            else if (c == quote) quote = '\0';
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '{') {
            ++depth;
        } else if (c == '}' && --depth == 0) {
            std::string type = trim(text.substr(1, i - 1));
            text = trim(text.substr(i + 1));
            return type;
        }
    }
    return {};
}

std::string takeParamName(std::string& text) {
    if (text.empty() || text.front() == '{' || text.front() == '-') return {};
    std::size_t end = text.find_first_of(" \t\r\n");
    std::string name = text.substr(0, end);
    if (text.front() == '[') {
        // An optional parameter, potentially with a default value.
        int depth = 0;
        char quote = '\0';
        end = std::string::npos;
        for (std::size_t i = 0; i < text.size(); ++i) {
            const char c = text[i];
            if (quote != '\0') {
                if (c == '\\' && i + 1 < text.size()) ++i;
                else if (c == quote) quote = '\0';
            } else if (c == '"' || c == '\'') {
                quote = c;
            } else if (c == '[') {
                ++depth;
            } else if (c == ']' && --depth == 0) {
                end = i + 1;
                break;
            }
        }
        if (end == std::string::npos) return {};
        name = trim(text.substr(1, end - 2));
        name = trim(name.substr(0, name.find('=')));
    }
    if (name.compare(0, 3, "...") == 0) name.erase(0, 3);
    if (name.empty()) return {};
    text = end == std::string::npos ? "" : trim(text.substr(end));
    if (text == "-" || (text.size() > 1 && text.front() == '-' && isSpace(text[1]))) {
        text = trim(text.substr(1));
    }
    return name;
}

void applyBlock(DocComment& doc, std::string tag, std::string text) {
    if (tag.empty() || tag == "description" || tag == "summary" || tag == "desc") {
        text = trim(text);
        if (text.empty()) return;
        if (!doc.summary.empty()) doc.summary += "\n\n";
        doc.summary += text;
        return;
    }
    if (tag == "arg" || tag == "argument") tag = "param";
    if (tag == "return") tag = "returns";
    if (tag == "exception") tag = "throws";
    if (tag == "prop") tag = "property";
    if (tag == "defaultValue" || tag == "defaultvalue") tag = "default";
    if (tag == "example") {
        // Remove padding lines while keeping indentation within the example.
        const std::size_t last = text.find_last_not_of(" \t\r\n");
        if (last != std::string::npos) {
            text.erase(last + 1);
            const std::size_t first = text.find_first_not_of(" \t\r\n");
            const std::size_t preceding = text.rfind('\n', first);
            if (preceding != std::string::npos) text.erase(0, preceding + 1);
            doc.tags.push_back({std::move(tag), std::move(text), {}});
        }
        return;
    }
    text = trim(text);
    std::string type;
    if (tag == "param" || tag == "returns" || tag == "throws" ||
        tag == "type" || tag == "property" || tag == "template") {
        type = takeType(text);
    }
    if (tag == "param") {
        std::string name = takeParamName(text);
        if (!name.empty()) {
            doc.params.push_back({std::move(name), std::move(text), std::move(type)});
            return;
        }
    }
    if (tag == "deprecated") doc.deprecated = true;
    doc.tags.push_back({std::move(tag), std::move(text), std::move(type)});
}

DocComment parseDocComment(const std::vector<std::string>& lines) {
    DocComment doc;
    std::string tag;
    std::string text;
    char fence = '\0';
    std::size_t fenceSize = 0;
    for (const std::string& raw : lines) {
        const std::string line = trim(raw);
        if (!line.empty() && (line.front() == 0x60 || line.front() == '~')) {
            std::size_t run = 0;
            while (run < line.size() && line[run] == line.front()) ++run;
            if (run >= 3 && fence == '\0') {
                fence = line.front();
                fenceSize = run;
            } else if (fence == line.front() && run >= fenceSize && run == line.size()) {
                fence = '\0';
            }
        }
        if (fence == '\0' && line.size() > 1 && line.front() == '@' &&
            std::isalpha(static_cast<unsigned char>(line[1]))) {
            applyBlock(doc, std::move(tag), std::move(text));
            const std::size_t end = line.find_first_of(" \t");
            tag = line.substr(1, end == std::string::npos ? end : end - 1);
            text = end == std::string::npos ? "" : trim(line.substr(end));
            continue;
        }
        if (!text.empty() || !tag.empty()) text += '\n';
        text += raw;
    }
    applyBlock(doc, std::move(tag), std::move(text));
    return doc;
}

}  // namespace

DocComment readDocComment(const SourceSpan& declaration,
                          const std::vector<SourceSpan>& comments) {
    if (comments.empty()) return {};
    const SourceFile& file = *declaration.file;
    const std::string_view text = file.text;
    const std::size_t start = declarationStart(text, declaration.begin.offset);
    auto it = std::upper_bound(comments.begin(), comments.end(), start,
        [](std::size_t offset, const SourceSpan& comment) {
            return offset < comment.end.offset;
        });
    if (it == comments.begin()) return {};
    --it;
    const SourceSpan& last = *it;
    if (last.file != &file) return {};
    const auto gap = text.substr(last.end.offset, start - last.end.offset);
    if (!onlySpace(gap) || file.positionAt(static_cast<std::uint32_t>(start)).line >
                              last.end.line + 1) {
        return {};
    }

    if (text[last.begin.offset + 1] == '*') {
        const std::size_t size = last.end.offset - last.begin.offset;
        if (size < 5 || text.substr(last.end.offset - 2, 2) != "*/") return {};
        DocComment doc = parseDocComment(
            blockDocLines(text.substr(last.begin.offset + 3, size - 5)));
        doc.source = last;
        return doc;
    }

    if (!atLineStart(text, last.begin.offset)) return {};
    const auto end = it + 1;
    while (it != comments.begin()) {
        const SourceSpan& previous = *(it - 1);
        if (text[previous.begin.offset + 1] != '/' ||
            previous.end.line + 1 != it->begin.line ||
            !onlySpace(text.substr(previous.end.offset,
                                   it->begin.offset - previous.end.offset)) ||
            !atLineStart(text, previous.begin.offset)) {
            break;
        }
        --it;
    }
    std::vector<std::string> lines;
    for (auto line = it; line != end; ++line) {
        std::string_view content = text.substr(line->begin.offset + 3,
            line->end.offset - line->begin.offset - 3);
        if (!content.empty() && content.front() == ' ') content.remove_prefix(1);
        lines.emplace_back(content);
    }
    DocComment doc = parseDocComment(lines);
    doc.source = SourceSpan::merge(*it, last);
    return doc;
}

// =============================================================================
// The Slice A directive scanner
// =============================================================================
std::vector<PerfCostDirective> scanAllowPerfCostDirectives(
    const SourceFile& file) {
    std::vector<PerfCostDirective> out;
    const std::vector<std::string> lines = splitLines(file.text);
    constexpr std::string_view kMarker = "@allowPerfCost(\"";
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string& raw = lines[i];
        std::size_t at = 0;
        while (at < raw.size() && isSpace(raw[at])) ++at;
        // A line comment only: trimmed line starts with `//` (covers `///`).
        if (raw.compare(at, 2, "//") != 0) continue;
        std::size_t search = at + 2;
        while (true) {
            const std::size_t found = raw.find(kMarker, search);
            if (found == std::string::npos) break;
            const std::size_t categoryBegin = found + kMarker.size();
            const std::size_t categoryEnd = raw.find('"', categoryBegin);
            if (categoryEnd != std::string::npos) {
                out.push_back(PerfCostDirective{
                    static_cast<std::uint32_t>(i + 1),
                    raw.substr(categoryBegin, categoryEnd - categoryBegin)});
            }
            if (categoryEnd == std::string::npos) break;
            search = categoryEnd + 1;
        }
    }
    return out;
}

}  // namespace cp3
