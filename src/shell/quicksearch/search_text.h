// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_QUICKSEARCH_SEARCH_TEXT_H_
#define CUTEFISH_SHELL_QUICKSEARCH_SEARCH_TEXT_H_

#include <optional>
#include <string>
#include <string_view>

namespace cutefish::shell {

enum class Punctuation {
    Dropped,
    AsSpace,
};

// Case folded, with accents and the stroke of đ taken off, so "cai dat"
// finds "Cài đặt".
std::u32string foldForSearch(std::string_view text, Punctuation punctuation = Punctuation::Dropped);

// Better first.
enum class MatchQuality {
    Prefix,
    WordStart,
    Inside,
};

// Both folded. The whole query anywhere, or else each of its words at the
// start of a word; nullopt when neither.
std::optional<MatchQuality> matchFolded(std::u32string_view text, std::u32string_view query);

// Folded both ways: without punctuation "wifi" finds "Wi-Fi", and with it
// as a space "nautilus" finds "org.gnome.Nautilus" at a word start.
struct SearchQuery {
    explicit SearchQuery(std::string_view query);

    std::u32string dropped;
    std::u32string spaced;
};

// The better of the two ways.
std::optional<MatchQuality> matchText(std::string_view text, const SearchQuery &query);

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_QUICKSEARCH_SEARCH_TEXT_H_
