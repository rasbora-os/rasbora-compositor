// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/quicksearch/calculator.h"

#include <cctype>
#include <charconv>
#include <cmath>

namespace cutefish::shell {

namespace {

// Nesting past this is refused rather than recursed into, whatever is pasted.
constexpr int kMaxDepth = 64;

class Parser
{
public:
    explicit Parser(std::string_view text)
        : m_text(text)
    {
    }

    std::optional<double> parse()
    {
        const std::optional<double> value = sum();
        skipSpaces();
        if (!value || m_pos != m_text.size() || m_operators == 0)
            return std::nullopt;
        return value;
    }

private:
    void skipSpaces()
    {
        while (m_pos < m_text.size() && m_text[m_pos] == ' ')
            ++m_pos;
    }

    // ASCII operators, and × and ÷ in UTF-8.
    char peekOperator()
    {
        skipSpaces();
        const std::string_view rest = m_text.substr(m_pos);
        if (rest.starts_with("\xC3\x97"))
            return '*';
        if (rest.starts_with("\xC3\xB7"))
            return '/';
        if (rest.empty())
            return 0;
        switch (rest.front()) {
        case '+':
        case '-':
        case '*':
        case '/':
        case '^':
        case '(':
        case ')':
            return rest.front();
        default:
            return 0;
        }
    }

    void takeOperator()
    {
        m_pos += (unsigned char)m_text[m_pos] >= 0x80 ? 2 : 1;
    }

    std::optional<double> sum()
    {
        std::optional<double> left = product();
        while (left) {
            const char op = peekOperator();
            if (op != '+' && op != '-')
                break;
            takeOperator();
            ++m_operators;
            const std::optional<double> right = product();
            if (!right)
                return std::nullopt;
            left = op == '+' ? *left + *right : *left - *right;
        }
        return left;
    }

    std::optional<double> product()
    {
        std::optional<double> left = power();
        while (left) {
            const char op = peekOperator();
            if (op != '*' && op != '/')
                break;
            takeOperator();
            ++m_operators;
            const std::optional<double> right = power();
            if (!right)
                return std::nullopt;
            left = op == '*' ? *left * *right : *left / *right;
        }
        return left;
    }

    // Right-associative, and above the sign of its base: -2^2 is -4.
    std::optional<double> power()
    {
        if (m_depth >= kMaxDepth)
            return std::nullopt;
        ++m_depth;
        const std::optional<double> value = signedPower();
        --m_depth;
        return value;
    }

    std::optional<double> signedPower()
    {
        if (peekOperator() == '-') {
            takeOperator();
            const std::optional<double> value = power();
            return value ? std::optional<double>(-*value) : std::nullopt;
        }
        if (peekOperator() == '+') {
            takeOperator();
            return power();
        }
        const std::optional<double> base = operand();
        if (!base || peekOperator() != '^')
            return base;
        takeOperator();
        ++m_operators;
        const std::optional<double> exponent = power();
        if (!exponent)
            return std::nullopt;
        return std::pow(*base, *exponent);
    }

    std::optional<double> operand()
    {
        if (peekOperator() == '(') {
            takeOperator();
            const std::optional<double> value = sum();
            if (!value || peekOperator() != ')')
                return std::nullopt;
            takeOperator();
            ++m_operators;
            return value;
        }
        skipSpaces();
        const char *begin = m_text.data() + m_pos;
        const char *end = m_text.data() + m_text.size();
        if (begin == end || !(std::isdigit((unsigned char)*begin) || *begin == '.'))
            return std::nullopt;
        double value = 0;
        const auto [next, error] = std::from_chars(begin, end, value, std::chars_format::fixed);
        if (error != std::errc())
            return std::nullopt;
        m_pos += size_t(next - begin);
        return value;
    }

    std::string_view m_text;
    size_t m_pos = 0;
    int m_operators = 0;
    int m_depth = 0;
};

} // namespace

std::optional<double> calculate(std::string_view expression)
{
    const std::optional<double> value = Parser(expression).parse();
    if (!value || !std::isfinite(*value))
        return std::nullopt;
    return value;
}

std::string formatNumber(double value)
{
    if (value == 0)
        return "0";
    char buffer[64];
    // Whole numbers that a double holds exactly are written out in full.
    const bool whole = std::trunc(value) == value && std::fabs(value) < 1e15;
    const auto [end, error] = whole ? std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::fixed, 0)
                                    : std::to_chars(buffer, buffer + sizeof(buffer), value,
                                                    std::chars_format::general, 12);
    if (error != std::errc())
        return {};
    return std::string(buffer, end);
}

} // namespace cutefish::shell
