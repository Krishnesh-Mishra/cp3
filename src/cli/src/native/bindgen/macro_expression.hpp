#pragma once

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "cp3/host/native_types.hpp"

namespace cp3::cli::native {

// Recognize a scalar expression before exposing a macro as a CP3 function.
// This grammar excludes identifiers other than the macro parameters, calls,
// statements, assignments, and token operators.
class ScalarMacroExpression {
public:
    ScalarMacroExpression(std::span<const std::string> tokens,
                          std::span<const std::string> parameters)
        : tokens_(tokens), parameters_(parameters), used_(parameters.size(), false) {}

    bool valid() {
        return expression(1, 0) && offset_ == tokens_.size() &&
            std::all_of(used_.begin(), used_.end(), [](bool used) { return used; });
    }

    // A value expression composed exclusively of parameters and addition
    // also supports CP3 strings (the generated C++ operands are strings).
    bool supportsStrings() const { return stringCompatible_; }

private:
    static int precedence(std::string_view token) {
        if (token == "||") return 2;
        if (token == "&&") return 3;
        if (token == "|") return 4;
        if (token == "^") return 5;
        if (token == "&") return 6;
        if (token == "==" || token == "!=") return 7;
        if (token == "<" || token == ">" || token == "<=" || token == ">=") return 8;
        if (token == "<<" || token == ">>") return 9;
        if (token == "+" || token == "-") return 10;
        if (token == "*" || token == "/" || token == "%") return 11;
        return 0;
    }

    bool consume(std::string_view token) {
        if (offset_ == tokens_.size() || tokens_[offset_] != token) return false;
        ++offset_;
        return true;
    }

    bool expression(int minimum, unsigned depth) {
        if (depth >= 64 || !primary(depth + 1)) return false;
        while (offset_ < tokens_.size()) {
            const int level = precedence(tokens_[offset_]);
            if (level < minimum) break;
            if (tokens_[offset_] != "+") stringCompatible_ = false;
            ++offset_;
            if (!expression(level + 1, depth + 1)) return false;
        }
        if (minimum == 1 && consume("?")) {
            stringCompatible_ = false;
            return expression(1, depth + 1) && consume(":") && expression(1, depth + 1);
        }
        return true;
    }

    bool primary(unsigned depth) {
        if (depth >= 64 || offset_ == tokens_.size()) return false;
        if (consume("(")) return expression(1, depth + 1) && consume(")");
        if (consume("+") || consume("-") || consume("!") || consume("~")) {
            stringCompatible_ = false;
            return primary(depth + 1);
        }
        const auto& token = tokens_[offset_++];
        const auto parameter = std::find(parameters_.begin(), parameters_.end(), token);
        if (parameter != parameters_.end()) {
            used_[static_cast<std::size_t>(parameter - parameters_.begin())] = true;
            return true;
        }
        if (token.empty() || (token.front() != '.' &&
            (token.front() < '0' || token.front() > '9'))) return false;
        stringCompatible_ = false;
        // Native macros frequently use suffixed C literals and hexadecimal
        // masks. Validate the literal without changing its spelling in C++.
        std::string integer = token;
        std::transform(integer.begin(), integer.end(), integer.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        const auto suffixStart = integer.find_last_not_of("ul");
        if (suffixStart != std::string::npos) {
            const auto suffix = integer.substr(suffixStart + 1);
            if (suffix.empty() || suffix == "u" || suffix == "l" || suffix == "ul" ||
                suffix == "lu" || suffix == "ll" || suffix == "ull" || suffix == "llu") {
                integer.resize(suffixStart + 1);
                if (integer.size() > 1 && integer.front() == '0' &&
                    !integer.starts_with("0x") && !integer.starts_with("0b")) integer.insert(1, "o");
                bool negative = false;
                unsigned __int128 magnitude = 0;
                if (parseExactIntegerLiteral(integer, negative, magnitude) && !negative) return true;
            }
        }
        std::string_view floating = token;
        if (floating.ends_with('f') || floating.ends_with('F') ||
            floating.ends_with('l') || floating.ends_with('L')) floating.remove_suffix(1);
        double number;
        auto format = std::chars_format::general;
        if (floating.starts_with("0x") || floating.starts_with("0X")) {
            floating.remove_prefix(2);
            format = std::chars_format::hex;
        }
        const auto result = std::from_chars(floating.data(), floating.data() + floating.size(), number, format);
        return result.ec == std::errc{} && result.ptr == floating.data() + floating.size();
    }

    std::span<const std::string> tokens_;
    std::span<const std::string> parameters_;
    std::vector<bool> used_;
    bool stringCompatible_ = true;
    std::size_t offset_ = 0;
};

}  // namespace cp3::cli::native
