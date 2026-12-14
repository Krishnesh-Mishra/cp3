// =============================================================================
// cp3/std/json_stream.hpp - the `std/json` streaming (push) scanner.
//
// OWNERSHIP: the std/json family (src/std/json/**). Additive to the
// generated-code ABI (D14): all code is `inline`/template, header-only. This
// is the include the generated C++ names (`#include "cp3/std/json.hpp"`);
// the dynamic value model lives in cp3/std/json_value.hpp and the reader in
// cp3/std/json_parse.hpp, whose error phrases and byte offsets this scanner
// mirrors.
//
// `StreamParser<Handler>` is an incremental JSON scanner: the caller feeds
// arbitrary byte chunks via `write()` (splits may fall anywhere - mid-string,
// mid-escape, mid-\uXXXX, mid-number, mid-literal) and closes the input with
// `end()`. A JSON-path pattern ("$" for each top-level value, "$.*" for the
// elements of a top-level array, "$.data" for the value of the top-level key
// `data`, "$.data.*" for the elements of the array under `data`, and in
// general "$" followed by zero or more ".segment" parts, a segment being "*"
// or a bare key) selects the value nodes whose COMPLETE RAW JSON TEXT is
// delivered as `handler(sliceText)` the moment the value completes - before
// end-of-input. The scanner only finds value boundaries and validates the
// structure (an explicit container stack, decoded object keys with \u
// surrogate-pair combining, duplicate keys rejected in every object, exactly
// the hand-written Parser's scalar grammar and diagnostics); typed conversion
// of each delivered slice happens outside, through the existing
// simdjson-backed builders.
// =============================================================================
#pragma once

#include <cstddef>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "cp3/std/buffer.hpp"
#include "cp3/std/json_value.hpp"
#include "cp3/std/json_parse.hpp"

namespace cp3::runtime::json {

template <class Handler>
class StreamParser {
    struct Impl {
        enum class Mode { Structural, String, Number, Literal };
        enum class StrState { Normal, Escape, Unicode };
        enum class NumState {
            Minus,
            IntDigits,
            NeedFracDigit,
            FracDigits,
            ExpStart,
            NeedExpDigit,
            ExpDigits,
        };
        enum class FrameState {
            ArrayValueOrEnd,
            ArrayValue,
            ArrayCommaOrEnd,
            ObjectKeyOrEnd,
            ObjectKey,
            ObjectColon,
            ObjectValue,
            ObjectCommaOrEnd,
        };

        // Tuning knob: below this many remaining bytes the two memchr calls
        // of the string fast scan cost more than scanning byte by byte.
        static constexpr std::size_t kStringFastScanMinRemaining = 32;

        struct Frame {
            bool isObject = false;
            FrameState state = FrameState::ArrayValueOrEnd;
            std::size_t nextIndex = 0;                 // Array
            std::string currentKey;                    // Object
            std::vector<std::string> seenKeys;         // Object (duplicates)
            std::string segment;                       // segment from the parent
            bool hasSegment = false;                   // false at the root
            bool isCaptureRoot = false;
        };

        Impl(std::string path, Handler handler)
            : handler(std::move(handler)) {
            pattern = parsePath(path);
            patternAllWildcard_ = true;
            for (const std::string& segment : pattern) {
                if (segment != "*") {
                    patternAllWildcard_ = false;
                    break;
                }
            }
        }

        bool isEnded() const { return ended_; }

        void write(const std::string& chunk) {
            if (dead_) throw ParseError(deadMessage_);
            if (ended_) throw ParseError("stream parser already ended");
            try {
                writeImpl(chunk);
            } catch (const std::exception& e) {
                markDead(e.what());
                throw;
            } catch (...) {
                markDead("stream parser failed");
                throw;
            }
        }

        void end() {
            if (dead_) throw ParseError(deadMessage_);
            if (ended_) return;  // repeat end() is a no-op
            try {
                endImpl();
                ended_ = true;
            } catch (const std::exception& e) {
                markDead(e.what());
                throw;
            } catch (...) {
                markDead("stream parser failed");
                throw;
            }
        }

    private:
        void markDead(const char* message) {
            dead_ = true;
            deadMessage_ = message;
        }

        // "$" followed by zero or more ".segment" parts; a segment is "*"
        // or [A-Za-z0-9_][A-Za-z0-9_-]*. Anything else is rejected here.
        static std::vector<std::string> parsePath(const std::string& path) {
            const auto invalid = [&path]() -> std::vector<std::string> {
                throw ParseError("invalid JSON path '" + path + "'");
            };
            const auto keyStart = [](char c) {
                return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                       (c >= '0' && c <= '9') || c == '_';
            };
            const auto keyRest = [&keyStart](char c) {
                return keyStart(c) || c == '-';
            };
            if (path.empty() || path[0] != '$') return invalid();
            std::vector<std::string> segments;
            std::size_t i = 1;
            while (i < path.size()) {
                if (path[i] != '.') return invalid();
                ++i;
                if (i >= path.size()) return invalid();
                if (path[i] == '*') {
                    segments.emplace_back("*");
                    ++i;
                    continue;
                }
                if (!keyStart(path[i])) return invalid();
                const std::size_t start = i;
                ++i;
                while (i < path.size() && keyRest(path[i])) ++i;
                segments.emplace_back(path.substr(start, i - start));
            }
            return segments;
        }

        [[noreturn]] void failAt(const std::string& what,
                                 std::size_t offset) const {
            throw ParseError(std::string("invalid JSON: ") + what +
                             " at offset " + std::to_string(offset));
        }

        [[noreturn]] void fail(const char* what) const {
            failAt(what, pos_);
        }

        void cap(char c) {
            if (capturing_) capture_.push_back(c);
        }

        void capAppend(const char* data, std::size_t count) {
            if (capturing_) capture_.append(data, count);
        }

        // Copy the slice out and clear the capture state BEFORE invoking
        // the handler; a handler exception propagates unchanged (and the
        // parser is then dead - see write()/end()).
        void deliverCapture() {
            std::string slice = capture_;
            capturing_ = false;
            capture_.clear();
            handler(slice);
        }

        void afterValueInParent() {
            if (stack_.empty()) return;
            Frame& top = stack_.back();
            if (top.isObject) {
                top.state = FrameState::ObjectCommaOrEnd;
            } else {
                top.state = FrameState::ArrayCommaOrEnd;
                ++top.nextIndex;
            }
        }

        // A scalar value just ended (string closed, or a number/literal
        // completed at a delimiter or at end-of-input).
        void completeScalarValue() {
            const bool root = scalarCaptureRoot_;
            scalarCaptureRoot_ = false;
            afterValueInParent();
            if (root) deliverCapture();
        }

        // The closing ']' or '}' (already identified by the caller) ends
        // the innermost container.
        void closeContainer(char c) {
            cap(c);
            const bool root = stack_.back().isCaptureRoot;
            if (stack_.back().isObject) {
                // Return the duplicate-key buffer to the free-list for the
                // next object frame (cleared when taken); the closed
                // object's keys are never read again.
                seenKeysPool_.push_back(
                    std::move(stack_.back().seenKeys));
            }
            stack_.pop_back();
            afterValueInParent();
            if (root) deliverCapture();
        }

        void replayBom() {
            std::string buffered = std::move(bomBuf_);
            bomBuf_.clear();
            bomMatched_ = 0;
            for (char c : buffered) {
                processByte(c);
                ++pos_;
            }
        }

        void writeImpl(const std::string& chunk) {
            static const unsigned char kBom[3] = {0xEF, 0xBB, 0xBF};
            const std::size_t n = chunk.size();
            std::size_t i = 0;
            // A leading UTF-8 BOM is skipped like the Parser's (pos_ starts
            // at 3, so error offsets count the BOM bytes), even when split
            // across chunks; a prefix that turns out not to be a BOM is
            // replayed as ordinary input bytes at their real offsets.
            while (!bomDone_ && i < n) {
                const unsigned char c =
                    static_cast<unsigned char>(chunk[i]);
                if (c == kBom[bomMatched_]) {
                    bomBuf_.push_back(chunk[i]);
                    ++bomMatched_;
                    ++i;
                    if (bomMatched_ == 3) {
                        bomDone_ = true;
                        bomMatched_ = 0;
                        bomBuf_.clear();
                        pos_ += 3;
                    }
                } else {
                    bomDone_ = true;
                    replayBom();
                }
            }
            while (i < n) {
                const std::size_t rem = n - i;
                if (mode_ == Mode::String &&
                    strState_ == StrState::Normal &&
                    (!stringIsKey_ || pendingStage_ == 0) &&
                    rem >= kStringFastScanMinRemaining) {
                    // Fast scan: bulk-append the run up to the next '"'
                    // or '\\'. Find the closing quote first and search
                    // for a backslash only before it: a slash at or after
                    // the quote cannot stop this scan (an escaped quote's
                    // backslash precedes it, so it is still found), and
                    // scanning past the quote for one was wasted work.
                    // Below the threshold the per-byte path runs instead.
                    const char* base = chunk.data();
                    const char* p = base + i;
                    const char* quote = static_cast<const char*>(
                        std::memchr(p, '"', rem));
                    const char* slash = static_cast<const char*>(std::memchr(
                        p, '\\',
                        quote ? static_cast<std::size_t>(quote - p) : rem));
                    const char* stop = slash ? slash : quote;
                    if (!stop) {
                        capAppend(p, rem);
                        if (stringIsKey_) keyBuf_.append(p, rem);
                        pos_ += rem;
                        i = n;
                        break;
                    }
                    const std::size_t span =
                        static_cast<std::size_t>(stop - p);
                    if (span) {
                        capAppend(p, span);
                        if (stringIsKey_) keyBuf_.append(p, span);
                        pos_ += span;
                        i += span;
                    }
                }
                const char c = chunk[i];
                processByte(c);
                ++pos_;
                ++i;
            }
        }

        void endImpl() {
            if (!bomDone_) {
                bomDone_ = true;
                replayBom();
            }
            const std::size_t eof = pos_;
            if (mode_ == Mode::String) {
                if (strState_ == StrState::Unicode) {
                    failAt("truncated \\u escape", hexStart_);
                }
                if (strState_ == StrState::Escape) {
                    failAt("unterminated escape", eof);
                }
                failAt("unterminated string", eof);
            }
            if (mode_ == Mode::Number) {
                switch (numState_) {
                    case NumState::Minus:
                        failAt("expected a digit", eof);
                    case NumState::NeedFracDigit:
                        failAt("expected a fraction digit", eof);
                    case NumState::ExpStart:
                    case NumState::NeedExpDigit:
                        failAt("expected an exponent digit", eof);
                    default:
                        break;
                }
                mode_ = Mode::Structural;
                completeScalarValue();
            }
            if (mode_ == Mode::Literal) {
                if (litIndex_ < litLen_) {
                    failAt("unexpected character", litStart_);
                }
                mode_ = Mode::Structural;
                completeScalarValue();
            }
            if (!stack_.empty()) {
                const Frame& top = stack_.back();
                const char* what = "unexpected character";
                if (top.isObject) {
                    switch (top.state) {
                        case FrameState::ObjectKeyOrEnd:
                        case FrameState::ObjectKey:
                            what = "expected a string key";
                            break;
                        case FrameState::ObjectColon:
                            what = "expected ':'";
                            break;
                        case FrameState::ObjectValue:
                            what = "unexpected character";
                            break;
                        case FrameState::ObjectCommaOrEnd:
                            what = "expected ',' or '}'";
                            break;
                        default:
                            break;
                    }
                } else {
                    switch (top.state) {
                        case FrameState::ArrayValueOrEnd:
                        case FrameState::ArrayValue:
                            what = "unexpected character";
                            break;
                        case FrameState::ArrayCommaOrEnd:
                            what = "expected ',' or ']'";
                            break;
                        default:
                            break;
                    }
                }
                failAt(what, eof);
            }
        }

        static bool isDelimiterByte(char c) {
            return c == ' ' || c == '\t' || c == '\n' || c == '\r' ||
                   c == ',' || c == ']' || c == '}';
        }

        // A pending number/literal met a byte that is neither a valid
        // continuation nor a delimiter: the scalar does not complete (and
        // is not delivered); the byte errors in the parent context -
        // "expected ',' or ..." inside a container, exactly like the
        // whole-document Parser, "unexpected character" at the top level.
        [[noreturn]] void failPendingScalar(char c) {
            if (stack_.empty()) fail("unexpected character");
            Frame& top = stack_.back();
            top.state = top.isObject ? FrameState::ObjectCommaOrEnd
                                     : FrameState::ArrayCommaOrEnd;
            processStructural(c);
            fail("unexpected character");
        }

        void processByte(char c) {
            if (mode_ == Mode::Number) {
                if (numberContinue(c)) return;
                if (!isDelimiterByte(c)) failPendingScalar(c);
                mode_ = Mode::Structural;
                completeScalarValue();
                processStructural(c);
                return;
            }
            if (mode_ == Mode::Literal) {
                if (litIndex_ < litLen_) {
                    if (c == litWord_[litIndex_]) {
                        cap(c);
                        ++litIndex_;
                        return;
                    }
                    // The Parser's consume() fails without advancing, so
                    // the offset is the literal's first byte.
                    failAt("unexpected character", litStart_);
                }
                if (!isDelimiterByte(c)) failPendingScalar(c);
                mode_ = Mode::Structural;
                completeScalarValue();
                processStructural(c);
                return;
            }
            if (mode_ == Mode::String) {
                processStringByte(c);
                return;
            }
            processStructural(c);
        }

        // Returns true when c was consumed as part of the number. States
        // that still owe a digit fail on a non-digit (mirroring
        // Parser::parseNumberLiteral); digit-complete states end the
        // number before c.
        bool numberContinue(char c) {
            const bool digit = parse_detail::isDigit(c);
            switch (numState_) {
                case NumState::Minus:
                    if (digit) {
                        cap(c);
                        numState_ = NumState::IntDigits;
                        return true;
                    }
                    fail("expected a digit");
                case NumState::IntDigits:
                    if (digit) { cap(c); return true; }
                    if (c == '.') {
                        cap(c);
                        numState_ = NumState::NeedFracDigit;
                        return true;
                    }
                    if (c == 'e' || c == 'E') {
                        cap(c);
                        numState_ = NumState::ExpStart;
                        return true;
                    }
                    return false;
                case NumState::NeedFracDigit:
                    if (digit) {
                        cap(c);
                        numState_ = NumState::FracDigits;
                        return true;
                    }
                    fail("expected a fraction digit");
                case NumState::FracDigits:
                    if (digit) { cap(c); return true; }
                    if (c == 'e' || c == 'E') {
                        cap(c);
                        numState_ = NumState::ExpStart;
                        return true;
                    }
                    return false;
                case NumState::ExpStart:
                    if (c == '+' || c == '-') {
                        cap(c);
                        numState_ = NumState::NeedExpDigit;
                        return true;
                    }
                    if (digit) {
                        cap(c);
                        numState_ = NumState::ExpDigits;
                        return true;
                    }
                    fail("expected an exponent digit");
                case NumState::NeedExpDigit:
                    if (digit) {
                        cap(c);
                        numState_ = NumState::ExpDigits;
                        return true;
                    }
                    fail("expected an exponent digit");
                case NumState::ExpDigits:
                    if (digit) { cap(c); return true; }
                    return false;
            }
            return false;
        }

        void processStructural(char c) {
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                cap(c);
                return;
            }
            if (stack_.empty()) {
                startValue(c);
                return;
            }
            const bool isObject = stack_.back().isObject;
            const FrameState state = stack_.back().state;
            if (isObject) {
                switch (state) {
                    case FrameState::ObjectKeyOrEnd:
                        if (c == '}') { closeContainer(c); return; }
                        if (c == '"') { startKeyString(c); return; }
                        fail("expected a string key");
                    case FrameState::ObjectKey:
                        if (c == '"') { startKeyString(c); return; }
                        fail("expected a string key");
                    case FrameState::ObjectColon:
                        if (c == ':') {
                            cap(c);
                            stack_.back().state = FrameState::ObjectValue;
                            return;
                        }
                        fail("expected ':'");
                    case FrameState::ObjectValue:
                        startValue(c);
                        return;
                    case FrameState::ObjectCommaOrEnd:
                        if (c == ',') {
                            cap(c);
                            stack_.back().state = FrameState::ObjectKey;
                            return;
                        }
                        if (c == '}') { closeContainer(c); return; }
                        fail("expected ',' or '}'");
                    default:
                        fail("unexpected character");
                }
            } else {
                switch (state) {
                    case FrameState::ArrayValueOrEnd:
                        if (c == ']') { closeContainer(c); return; }
                        startValue(c);
                        return;
                    case FrameState::ArrayValue:
                        startValue(c);
                        return;
                    case FrameState::ArrayCommaOrEnd:
                        if (c == ',') {
                            cap(c);
                            stack_.back().state = FrameState::ArrayValue;
                            return;
                        }
                        if (c == ']') { closeContainer(c); return; }
                        fail("expected ',' or ']'");
                    default:
                        fail("unexpected character");
                }
            }
        }

        // c is the first byte of a value in the current context (top
        // level, an array element, or an object field value).
        void startValue(char c) {
            if (c != '{' && c != '[' && c != '"' && c != 't' && c != 'f' &&
                c != 'n' && c != '-' && !parse_detail::isDigit(c)) {
                fail("unexpected character");
            }
            // The node's path: each open frame's segment from its parent,
            // then this node's own segment (array index in decimal, or the
            // decoded object key). It matches when the depth equals the
            // pattern length and every segment is "*" or equal. Segments
            // are compared as views (into frame.segment / the parent's
            // currentKey, or a stack buffer for the index) - nothing is
            // copied per value; only a container's own segment is copied,
            // into its frame, for its descendants. An all-wildcard pattern
            // needs no segment at all: depth alone decides the match.
            const bool hasNodeSegment = !stack_.empty();
            std::size_t nodeDepth = hasNodeSegment ? 1 : 0;
            for (const Frame& frame : stack_) {
                if (frame.hasSegment) ++nodeDepth;
            }
            char indexBuf[32];
            std::string_view nodeSegment;
            const Frame* top = hasNodeSegment ? &stack_.back() : nullptr;
            if (top != nullptr && !patternAllWildcard_) {
                if (top->isObject) {
                    nodeSegment = top->currentKey;
                } else {
                    char reversed[32];
                    std::size_t reversedLen = 0;
                    std::size_t index = top->nextIndex;
                    do {
                        reversed[reversedLen++] =
                            static_cast<char>('0' + index % 10);
                        index /= 10;
                    } while (index != 0);
                    for (std::size_t k = 0; k < reversedLen; ++k) {
                        indexBuf[k] = reversed[reversedLen - 1 - k];
                    }
                    nodeSegment = std::string_view(indexBuf, reversedLen);
                }
            }
            bool matches = nodeDepth == pattern.size();
            if (matches && !patternAllWildcard_) {
                std::size_t k = 0;
                for (const Frame& frame : stack_) {
                    if (!frame.hasSegment) continue;
                    if (pattern[k] != "*" && pattern[k] != frame.segment) {
                        matches = false;
                        break;
                    }
                    ++k;
                }
                if (matches && hasNodeSegment && pattern[k] != "*" &&
                    std::string_view(pattern[k]) != nodeSegment) {
                    matches = false;
                }
            }
            // A matched container captures its nested values as part of
            // its slice; matched nodes never nest (one fixed depth), so a
            // single capture buffer suffices.
            const bool startsCapture = matches && !capturing_;
            if (startsCapture) {
                capturing_ = true;
                capture_.clear();
            }
            if (c == '{' || c == '[') {
                cap(c);
                Frame frame;
                frame.isObject = c == '{';
                frame.state = frame.isObject ? FrameState::ObjectKeyOrEnd
                                             : FrameState::ArrayValueOrEnd;
                if (hasNodeSegment && !patternAllWildcard_) {
                    frame.segment.assign(nodeSegment.data(),
                                         nodeSegment.size());
                }
                frame.hasSegment = hasNodeSegment;
                if (frame.isObject && !seenKeysPool_.empty()) {
                    frame.seenKeys = std::move(seenKeysPool_.back());
                    seenKeysPool_.pop_back();
                    frame.seenKeys.clear();
                }
                frame.isCaptureRoot = startsCapture;
                stack_.push_back(std::move(frame));
                return;
            }
            if (c == '"') {
                cap(c);
                mode_ = Mode::String;
                stringIsKey_ = false;
                strState_ = StrState::Normal;
                pendingStage_ = 0;
                unicodeIsSecond_ = false;
                scalarCaptureRoot_ = startsCapture;
                return;
            }
            if (c == 't' || c == 'f' || c == 'n') {
                cap(c);
                mode_ = Mode::Literal;
                litWord_ = c == 't' ? "true" : (c == 'f' ? "false" : "null");
                litLen_ = std::char_traits<char>::length(litWord_);
                litIndex_ = 1;
                litStart_ = pos_;
                scalarCaptureRoot_ = startsCapture;
                return;
            }
            cap(c);
            mode_ = Mode::Number;
            numState_ = c == '-' ? NumState::Minus : NumState::IntDigits;
            scalarCaptureRoot_ = startsCapture;
        }

        void startKeyString(char c) {
            cap(c);
            mode_ = Mode::String;
            stringIsKey_ = true;
            strState_ = StrState::Normal;
            keyBuf_.clear();
            pendingStage_ = 0;
            unicodeIsSecond_ = false;
        }

        void completeKey() {
            // pos_ is the closing quote; the Parser reports a duplicate
            // just past it.
            Frame& top = stack_.back();
            for (const std::string& seen : top.seenKeys) {
                if (seen == keyBuf_) {
                    failAt("duplicate key '" + keyBuf_ + "'", pos_ + 1);
                }
            }
            top.seenKeys.push_back(keyBuf_);
            top.currentKey = keyBuf_;
            keyBuf_.clear();
            top.state = FrameState::ObjectColon;
            mode_ = Mode::Structural;
            stringIsKey_ = false;
            pendingStage_ = 0;
        }

        // A decoded \u code unit for a key: a high surrogate is held
        // pending a possible following \uDC00-\uDFFF (the Parser's
        // appendEscapedUtf8 lookahead, surviving chunk splits); anything
        // else - lone surrogates included - is encoded as its code point.
        void finishKeyCodeUnit(unsigned code) {
            if (unicodeIsSecond_) {
                if (code >= 0xDC00u && code <= 0xDFFFu) {
                    const unsigned combined =
                        0x10000u + ((pendingCode_ - 0xD800u) << 10) +
                        (code - 0xDC00u);
                    parse_detail::appendUtf8(combined, keyBuf_);
                    pendingStage_ = 0;
                    return;
                }
                parse_detail::appendUtf8(pendingCode_, keyBuf_);
                pendingStage_ = 0;
            }
            if (code >= 0xD800u && code <= 0xDBFFu) {
                pendingCode_ = code;
                pendingStage_ = 1;
            } else {
                parse_detail::appendUtf8(code, keyBuf_);
            }
        }

        void processStringByte(char c) {
            switch (strState_) {
                case StrState::Normal: {
                    if (c == '"') {
                        cap(c);
                        if (stringIsKey_) {
                            if (pendingStage_ == 1) {
                                parse_detail::appendUtf8(pendingCode_,
                                                         keyBuf_);
                                pendingStage_ = 0;
                            }
                            completeKey();
                        } else {
                            mode_ = Mode::Structural;
                            completeScalarValue();
                        }
                        return;
                    }
                    if (c == '\\') {
                        cap(c);
                        if (stringIsKey_ && pendingStage_ == 1) {
                            pendingStage_ = 2;
                        }
                        strState_ = StrState::Escape;
                        return;
                    }
                    cap(c);
                    if (stringIsKey_) {
                        if (pendingStage_ == 1) {
                            parse_detail::appendUtf8(pendingCode_, keyBuf_);
                            pendingStage_ = 0;
                        }
                        keyBuf_.push_back(c);
                    }
                    return;
                }
                case StrState::Escape: {
                    cap(c);
                    if (c == 'u') {
                        strState_ = StrState::Unicode;
                        hexRemaining_ = 4;
                        hexCode_ = 0;
                        hexStart_ = pos_ + 1;
                        unicodeIsSecond_ =
                            stringIsKey_ && pendingStage_ == 2;
                        return;
                    }
                    char decoded = c;
                    switch (c) {
                        case '"': decoded = '"'; break;
                        case '\\': decoded = '\\'; break;
                        case '/': decoded = '/'; break;
                        case 'b': decoded = '\b'; break;
                        case 'f': decoded = '\f'; break;
                        case 'n': decoded = '\n'; break;
                        case 'r': decoded = '\r'; break;
                        case 't': decoded = '\t'; break;
                        // Past the escape char, like the Parser.
                        default: failAt("unknown escape", pos_ + 1);
                    }
                    if (stringIsKey_) {
                        if (pendingStage_ == 2) {
                            parse_detail::appendUtf8(pendingCode_, keyBuf_);
                            pendingStage_ = 0;
                        }
                        keyBuf_.push_back(decoded);
                    }
                    strState_ = StrState::Normal;
                    return;
                }
                case StrState::Unicode: {
                    cap(c);
                    const int digit = parse_detail::hexDigit(c);
                    if (digit < 0) failAt("bad \\u escape", hexStart_);
                    hexCode_ = hexCode_ * 16u +
                               static_cast<unsigned>(digit);
                    if (--hexRemaining_ > 0) return;
                    strState_ = StrState::Normal;
                    if (stringIsKey_) finishKeyCodeUnit(hexCode_);
                    unicodeIsSecond_ = false;
                    return;
                }
            }
        }

        Handler handler;
        std::vector<std::string> pattern;
        bool patternAllWildcard_ = false;
        std::vector<Frame> stack_;
        // Free-list of closed object frames' seenKeys buffers, reused
        // (cleared) by the next object frame instead of reallocating.
        std::vector<std::vector<std::string>> seenKeysPool_;
        std::size_t pos_ = 0;
        bool ended_ = false;
        bool dead_ = false;
        std::string deadMessage_;

        Mode mode_ = Mode::Structural;

        bool bomDone_ = false;
        int bomMatched_ = 0;
        std::string bomBuf_;

        bool capturing_ = false;
        std::string capture_;

        bool stringIsKey_ = false;
        StrState strState_ = StrState::Normal;
        std::string keyBuf_;
        int pendingStage_ = 0;
        unsigned pendingCode_ = 0;
        bool unicodeIsSecond_ = false;
        int hexRemaining_ = 0;
        unsigned hexCode_ = 0;
        std::size_t hexStart_ = 0;
        bool scalarCaptureRoot_ = false;

        NumState numState_ = NumState::IntDigits;

        const char* litWord_ = nullptr;
        std::size_t litLen_ = 0;
        std::size_t litIndex_ = 0;
        std::size_t litStart_ = 0;

    };

public:
    StreamParser(std::string path, Handler handler)
        : impl_(std::make_shared<Impl>(std::move(path), std::move(handler))) {}

    void write(const std::string& chunk) const { impl_->write(chunk); }

    // `Buffer` chunks (e.g. forwarded `fs.readFileStream` data events): fed
    // as their raw bytes, like `std/fs` WriteStream's Buffer overload.
    void write(const ::cp3::runtime::buffer::Buffer& chunk) const {
        impl_->write(chunk.bytes());
    }

    void end() const { impl_->end(); }

    bool isEnded() const { return impl_->isEnded(); }

private:
    std::shared_ptr<Impl> impl_;
};

}  // namespace cp3::runtime::json
