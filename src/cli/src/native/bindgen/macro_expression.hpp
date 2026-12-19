#pragma once

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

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
            ++offset_;
            if (!expression(level + 1, depth + 1)) return false;
        }
        if (minimum == 1 && consume("?")) {
            return expression(1, depth + 1) && consume(":") && expression(1, depth + 1);
        }
        return true;
    }

    bool primary(unsigned depth) {
        if (depth >= 64 || offset_ == tokens_.size()) return false;
        if (consume("(")) return expression(1, depth + 1) && consume(")");
        if (consume("+") || consume("-") || consume("!") || consume("~")) return primary(depth + 1);
        const auto& token = tokens_[offset_++];
        const auto parameter = std::find(parameters_.begin(), parameters_.end(), token);
        if (parameter != parameters_.end()) {
            used_[static_cast<std::size_t>(parameter - parameters_.begin())] = true;
            return true;
        }
        if (token.empty() || (token.front() != '.' &&
            (token.front() < '0' || token.front() > '9'))) return false;
        double number;
        const auto result = std::from_chars(token.data(), token.data() + token.size(), number);
        return result.ec == std::errc{} && result.ptr == token.data() + token.size();
    }

    std::span<const std::string> tokens_;
    std::span<const std::string> parameters_;
    std::vector<bool> used_;
    std::size_t offset_ = 0;
};

}  // namespace cp3::cli::native
