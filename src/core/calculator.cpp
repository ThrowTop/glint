#include "core/calculator.h"

#include <charconv>
#include <cmath>
#include <format>
#include <numbers>
#include <utility>

namespace launcher {
namespace {

constexpr std::pair<std::string_view, double (*)(double)> functions[] = {
    {"sqrt", [](double x) { return std::sqrt(x); }}, {"abs", [](double x) { return std::abs(x); }},
    {"round", [](double x) { return std::round(x); }}, {"floor", [](double x) { return std::floor(x); }},
    {"ceil", [](double x) { return std::ceil(x); }}, {"sin", [](double x) { return std::sin(x); }},
    {"cos", [](double x) { return std::cos(x); }}, {"tan", [](double x) { return std::tan(x); }},
    {"ln", [](double x) { return std::log(x); }}, {"log", [](double x) { return std::log10(x); }}};

class Parser {
public:
    explicit Parser(std::string_view text) : rest_(text) {}

    std::optional<double> parse() {
        const double value = sum();
        skipSpaces();
        if (failed_ || !rest_.empty() || !calculated_ || !std::isfinite(value))
            return std::nullopt;
        return value;
    }

private:
    void skipSpaces() {
        while (rest_.starts_with(' '))
            rest_.remove_prefix(1);
    }

    bool take(std::string_view token) {
        skipSpaces();
        if (!rest_.starts_with(token))
            return false;
        rest_.remove_prefix(token.size());
        return true;
    }

    // Whether a number, name or bracket follows, so that the % before it divides instead of meaning percent.
    bool valueFollows() {
        skipSpaces();
        return !rest_.empty() && ((rest_[0] >= '0' && rest_[0] <= '9') || (rest_[0] >= 'a' && rest_[0] <= 'z') ||
                                     rest_[0] == '.' || rest_[0] == '(');
    }

    double sum() {
        double value = product();
        while (!failed_) {
            if (take("+"))
                value += operand(&Parser::product);
            else if (take("-"))
                value -= operand(&Parser::product);
            else
                break;
        }
        return value;
    }

    double product() {
        double value = sign();
        while (!failed_) {
            if (take("*") || take("\u00D7"))
                value *= operand(&Parser::sign);
            else if (take("/") || take("\u00F7"))
                value /= operand(&Parser::sign);
            else if (take("mod") || take("%"))
                value = std::fmod(value, operand(&Parser::sign));
            else
                break;
        }
        return value;
    }

    double operand(double (Parser::*parse)()) {
        calculated_ = true;
        return (this->*parse)();
    }

    double sign() {
        // Every level of brackets and every sign goes through here.
        if (++depth_ > 200)
            failed_ = true;
        double value = 0;
        if (!failed_)
            value = take("-") ? -sign() : take("+") ? sign() : power();
        --depth_;
        return value;
    }

    double power() {
        double value = primary();
        while (!failed_) {
            const std::string_view before = rest_;
            if (!take("%"))
                break;
            if (valueFollows()) {
                rest_ = before;
                break;
            }
            value /= 100;
            calculated_ = true;
        }
        // From the right: 2^3^2 is 2^9.
        if (!failed_ && take("^"))
            value = std::pow(value, operand(&Parser::sign));
        return value;
    }

    double primary() {
        if (take("(")) {
            const double value = sum();
            // The last bracket may be missing while it is being typed.
            if (!take(")") && !rest_.empty())
                failed_ = true;
            return value;
        }
        if (!rest_.empty() && rest_[0] >= 'a' && rest_[0] <= 'z') {
            for (const auto& [name, function] : functions) {
                if (take(name)) {
                    skipSpaces();
                    if (!rest_.starts_with('('))
                        failed_ = true;
                    calculated_ = true;
                    return failed_ ? 0 : function(primary());
                }
            }
            if (take("pi"))
                return std::numbers::pi;
            if (take("e"))
                return std::numbers::e;
            failed_ = true;
            return 0;
        }
        double value = 0;
        const auto [end, error] =
            std::from_chars(rest_.data(), rest_.data() + rest_.size(), value, std::chars_format::fixed);
        if (error != std::errc() || rest_.starts_with('-'))
            failed_ = true;
        else
            rest_.remove_prefix(static_cast<size_t>(end - rest_.data()));
        return value;
    }

    std::string_view rest_;
    int depth_ = 0;
    bool failed_ = false;
    bool calculated_ = false;
};

} // namespace

std::optional<std::string> calculate(std::string_view text) {
    std::string small(text);
    for (char& c : small) {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    const std::optional<double> value = Parser(small).parse();
    if (!value)
        return std::nullopt;
    // Whole numbers in full as far as a double holds them; otherwise 12 digits, which hides that 0.1 + 0.2 is not 0.3.
    if (std::abs(*value) < 9007199254740992.0 && *value == std::trunc(*value))
        return std::format("{:.0f}", *value + 0.0);
    return std::format("{:.12g}", *value);
}

} // namespace launcher
