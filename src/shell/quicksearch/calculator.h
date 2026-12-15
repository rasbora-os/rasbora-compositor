// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_QUICKSEARCH_CALCULATOR_H_
#define CUTEFISH_SHELL_QUICKSEARCH_CALCULATOR_H_

#include <optional>
#include <string>
#include <string_view>

namespace cutefish::shell {

// Arithmetic as typed into the search: + - * / ^, × and ÷, parentheses and
// decimal points. Nullopt for anything else, for a bare number, and for a
// result that is not finite.
std::optional<double> calculate(std::string_view expression);

// Whole numbers below 10^15 in full, others to twelve significant digits; a
// point for the decimals whatever the locale, and no trailing zeros.
std::string formatNumber(double value);

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_QUICKSEARCH_CALCULATOR_H_
