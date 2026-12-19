// =============================================================================
// src/cli/src/commands/lsp_intel_complete.cpp - completion (context detection).
//
// OWNERSHIP: cli module (src/cli/**). Implements completeAt
// (detail/lsp_intel.hpp).
//
// completeAt decides where the cursor sits from the raw text and one lexical
// pass (partial word, `receiver.|`, an import specifier string, a
// comment/template) and then delegates to the three answer builders declared
// in detail/lsp_intel_complete.hpp: memberCandidates (probe-validated,
// lsp_intel_members.cpp), importSpecifierCandidates and generalCandidates
// (lsp_intel_names.cpp).
//
// Everything is bounded and total: a broken document lexes with recovery, an
// unparseable probe degrades to an empty list, and the try/catch in the hook
// factory keeps the server alive.
// =============================================================================
#include "detail/lsp/lsp_intel_complete.hpp"
#include "detail/lsp/lsp_intel_docs.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "cp3/core/ast.hpp"
#include "cp3/diag/diagnostic.hpp"
#include "cp3/lexer.hpp"
#include "cp3/lsp.hpp"
#include "cp3/std_surface.hpp"
#include "cp3/core/source.hpp"
#include "cp3/core/token.hpp"

namespace cp3::cli {
namespace {

// -----------------------------------------------------------------------------
// Text helpers
// -----------------------------------------------------------------------------

bool isIdentChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '$';
}

std::uint32_t wordBeginAt(const std::string& text, std::uint32_t offset) {
    std::uint32_t at = offset;
    while (at > 0 && isIdentChar(text[at - 1])) --at;
    return at;
}

std::vector<lsp::CompletionCandidate> docTagCandidates(
    std::string_view text, const SourceSpan& comment, std::uint32_t offset) {
    const std::uint32_t word = wordBeginAt(comment.file->text, offset);
    if (word <= comment.begin.offset || text[word - 1] != '@') return {};
    const std::string_view prefix = text.substr(word, offset - word);
    const bool inlineTag = word >= 2 && text[word - 2] == '{';
    if (!inlineTag) {
        const std::size_t line = text.find_last_of("\r\n", word - 1);
        const std::size_t start = line == std::string_view::npos ? 0 : line + 1;
        const std::size_t begin = std::max<std::size_t>(start, comment.begin.offset);
        if (text.substr(begin, word - begin - 1).find_first_not_of(" /*\t") !=
            std::string_view::npos) return {};
    }
    struct Tag { std::string_view name; const char* description; };
    static constexpr Tag tags[] = {
        {"param", "Describe a parameter."}, {"returns", "Describe the returned value."},
        {"throws", "Describe an error the call can throw."},
        {"deprecated", "Mark the declaration as deprecated and explain what to use."},
        {"example", "Show how to use the declaration."}, {"see", "Refer to related documentation."},
        {"remarks", "Add details about usage."}, {"since", "Record the version that introduced it."},
        {"default", "Describe the default value."}, {"type", "Document the type."},
        {"template", "Describe a type parameter."}, {"property", "Describe a property."},
        {"description", "Describe the declaration."}, {"author", "Record the author."},
        {"version", "Record the version."}
    };
    std::vector<lsp::CompletionCandidate> result;
    const auto append = [&](const Tag& tag) {
        if (!tag.name.starts_with(prefix)) return;
        lsp::CompletionCandidate candidate;
        candidate.label = "@" + std::string(tag.name);
        candidate.kind = 14;  // Keyword
        candidate.documentation = tag.description;
        candidate.insertText = std::string(tag.name) + " ";
        candidate.insertTextFormat = 2;
        result.push_back(std::move(candidate));
    };
    if (inlineTag) {
        append({"link", "Link to a declaration or URL."});
    } else {
        for (const Tag& tag : tags) append(tag);
    }
    return result;
}

// Start of the receiver expression ending at `dot`: maximal run of identifier
// chars, dots, optional-chain markers and balanced brackets/parens (bounded).
std::uint32_t scanReceiverBegin(const std::string& text, std::uint32_t dot) {
    const std::uint32_t floor = dot > 200 ? dot - 200 : 0;
    std::uint32_t at = dot;
    while (at > floor) {
        const char c = text[at - 1];
        if (c == '?' || isIdentChar(c) || c == '.') {
            --at;
            continue;
        }
        if (c == ')' || c == ']' || c == '}') {
            const char open = c == ')' ? '(' : (c == ']' ? '[' : '{');
            int depth = 1;
            std::uint32_t back = at - 1;
            while (back > floor && depth > 0) {
                const char d = text[back - 1];
                if (d == c) {
                    ++depth;
                } else if (d == open) {
                    --depth;
                }
                --back;
            }
            at = back;
            continue;
        }
        break;
    }
    return at;
}

}  // namespace

// Last identifier-shaped word in `text`. Shared with the member builder
// (declared in detail/lsp_intel_complete.hpp).
std::string lastIdentifier(const std::string& text) {
    std::size_t end = text.size();
    while (end > 0 && !isIdentChar(text[end - 1])) --end;
    std::size_t begin = end;
    while (begin > 0 && isIdentChar(text[begin - 1])) --begin;
    return text.substr(begin, end - begin);
}

namespace {

// -----------------------------------------------------------------------------
// Context detection (token stream around the cursor)
// -----------------------------------------------------------------------------

const Token* tokenAt(const std::vector<Token>& tokens, std::uint32_t offset) {
    for (const Token& token : tokens) {
        if (token.kind == TokenKind::EndOfFile) return nullptr;
        if (offset <= token.span.begin.offset) return nullptr;
        if (offset <= token.span.end.offset) return &token;
    }
    return nullptr;
}

bool insideToken(const Token& token, std::uint32_t offset) {
    if (offset <= token.span.begin.offset) return false;
    if (offset < token.span.end.offset) return true;
    return token.unterminated && offset <= token.span.end.offset;
}

bool isTrivia(TokenKind kind) {
    return kind == TokenKind::LineComment || kind == TokenKind::BlockComment;
}

bool isStringKind(TokenKind kind) { return kind == TokenKind::StringLiteral; }

bool isTemplateKind(TokenKind kind) {
    return kind == TokenKind::TemplateString || kind == TokenKind::TemplateHead ||
           kind == TokenKind::TemplateMiddle || kind == TokenKind::TemplateTail;
}

// True when the string token follows `from` (or `import`): the cursor is then
// inside a module specifier. Purely lexical, so it also holds for the
// unterminated string the user is still typing.
bool specifierString(const std::vector<Token>& tokens, const Token& stringToken) {
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        if (tokens[i].span.begin.offset != stringToken.span.begin.offset) continue;
        for (std::size_t j = i; j-- > 0;) {
            if (isTrivia(tokens[j].kind)) continue;
            return tokens[j].kind == TokenKind::KwFrom ||
                   tokens[j].kind == TokenKind::KwImport;
        }
        return false;
    }
    return false;
}

CompletionContext detectContext(const std::vector<Token>& tokens,
                                const std::string& text, std::uint32_t offset) {
    CompletionContext context;
    context.wordBegin = wordBeginAt(text, offset);
    if (context.wordBegin > 0 && text[context.wordBegin - 1] == '.') {
        const std::uint32_t dot = context.wordBegin - 1;
        const bool rangeOperator = dot > 0 && text[dot - 1] == '.';  // `0..`
        if (!rangeOperator) {
            context.member = true;
            context.dot = dot;
            context.receiverBegin = scanReceiverBegin(text, dot);
        }
    }
    const Token* token = tokenAt(tokens, offset);
    if (token == nullptr) return context;
    if (!isTrivia(token->kind) && !isStringKind(token->kind) &&
        !isTemplateKind(token->kind)) {
        return context;
    }
    const bool eolComment = token->kind == TokenKind::LineComment &&
                            offset == token->span.end.offset;
    if (!insideToken(*token, offset) && !eolComment) return context;
    context.member = false;
    if (isStringKind(token->kind) && specifierString(tokens, *token)) {
        context.importSpecifier = true;
        context.stringBegin = token->span.begin.offset;
        return context;
    }
    if (isStringKind(token->kind)) {
        context.stringLiteral = true;
        context.stringBegin = token->span.begin.offset;
        return context;
    }
    context.blocked = true;
    return context;
}

}  // namespace

std::vector<lsp::CompletionCandidate> completeAt(const std::string& path,
                                                 const std::string& text,
                                                 std::uint32_t line,
                                                 std::uint32_t column) {
    auto document = analyzeDocument(path, text);
    if (document->file == nullptr) return {};
    const std::uint32_t offset = offsetOf(*document->file, line, column);
    // One lexical pass for the cursor context (kept alive for the token views).
    SourceManager lexerSources;
    SourceFile* lexed = lexerSources.addFile(path, text);
    if (lexed == nullptr) return {};
    CollectingDiagnosticSink sink;
    Lexer lexer(*lexed, sink);
    TokenStream stream = lexer.lex();
    for (const SourceSpan& comment : stream.takeDocComments()) {
        if (offset < comment.begin.offset) break;
        const bool lineDoc = text[comment.begin.offset + 1] == '/';
        const bool closed = !lineDoc && comment.end.offset >= 2 &&
            text.compare(comment.end.offset - 2, 2, "*/") == 0;
        if (offset < comment.end.offset || (!closed && offset == comment.end.offset)) {
            return docTagCandidates(text, comment, offset);
        }
    }
    const auto& tokens = stream.tokens();
    CompletionContext context = detectContext(tokens, text, offset);
    if (context.blocked) return {};
    // The token under the cursor is usually the unfinished identifier being
    // typed (`re`, `con`, `num`). Classify the grammar position immediately
    // before that prefix so statement keywords and type names remain offered.
    const std::uint32_t grammarOffset = context.wordBegin;
    context.position = classifyPosition(*document, tokens, text, grammarOffset);
    context.awaitAllowed = awaitAllowedAt(*document, offset);
    context.expectedType = expectedArgumentTypeAt(*document, offset);
    if (context.importSpecifier) {
        return importSpecifierCandidates(text, context, offset);
    }
    if (context.position == CompletionPosition::ImportClause) {
        // The named exports of the module the import statement names win over
        // the clause keywords. A module with no named exports (or an unknown
        // one) offers just the keywords the clause grammar admits — the
        // expression catalog has no place inside an import list.
        if (std::vector<lsp::CompletionCandidate> named =
                importNamedCandidates(text, offset);
            !named.empty()) {
            return named;
        }
        return incompleteCandidates(CompletionPosition::ImportClause,
                                    context.awaitAllowed);
    }
    if (context.stringLiteral) {
        if (!analysisReady(*document)) return {};
        return stringArgumentCandidates(*document, offset);
    }
    if (context.member) {
        auto candidates = memberCandidates(*document, text, context, offset);
        if (!analysisReady(*document) || candidates.empty()) return candidates;
        const Expr* receiver = nullptr;
        forEachNode(*document->entry->ast, [&](const Node& node) {
            if (!node.span.valid() || node.span.file != document->file ||
                node.span.end.offset != context.dot) return;
            if (const auto* expr = dynamic_cast<const Expr*>(&node)) {
                if (!receiver || expr->span.length() > receiver->span.length()) receiver = expr;
            }
        });
        const Type* type = receiver ? document->sema.typeOf(receiver->nodeId) : nullptr;
        applyMemberCompletionDocs(*document, receiver, type, candidates);
        return candidates;
    }
    if (!analysisReady(*document)) {
        return incompleteCandidates(context.position, context.awaitAllowed);
    }
    // The syntactic position decides which keywords may be offered and which
    // names are in scope (lsp_intel_scope.cpp).
    return generalCandidates(*document, context, offset);
}

}  // namespace cp3::cli
