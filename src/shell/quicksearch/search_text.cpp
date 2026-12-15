// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/quicksearch/search_text.h"

#include <algorithm>
#include <vector>

#include <unicode/uchar.h>
#include <unicode/unorm2.h>
#include <unicode/utf16.h>

#include "base/strings.h"

namespace cutefish::shell {

static std::u16string decomposed(const std::u16string &text)
{
    UErrorCode status = U_ZERO_ERROR;
    const UNormalizer2 *nfd = unorm2_getNFDInstance(&status);
    if (U_FAILURE(status))
        return text;
    std::u16string result(text.size() * 2 + 8, u'\0');
    for (int attempt = 0; attempt < 2; ++attempt) {
        status = U_ZERO_ERROR;
        const int32_t length = unorm2_normalize(nfd, reinterpret_cast<const UChar *>(text.data()),
                                                int32_t(text.size()), reinterpret_cast<UChar *>(result.data()),
                                                int32_t(result.size()), &status);
        if (status == U_BUFFER_OVERFLOW_ERROR) {
            result.resize(size_t(length));
            continue;
        }
        if (U_FAILURE(status))
            return text;
        result.resize(size_t(length));
        return result;
    }
    return text;
}

std::u32string foldForSearch(std::string_view text, Punctuation punctuation)
{
    const std::u16string source = decomposed(base::strings::utf8ToUtf16(text));
    std::u32string result;
    result.reserve(source.size());
    for (int32_t i = 0; i < int32_t(source.size());) {
        UChar32 c;
        U16_NEXT(source.data(), i, int32_t(source.size()), c);
        if (u_charType(c) == U_NON_SPACING_MARK)
            continue;
        if (u_ispunct(c)) {
            if (punctuation == Punctuation::AsSpace)
                result.push_back(U' ');
            continue;
        }
        if (c == 0x0110 || c == 0x0111)
            c = 'd';
        result.push_back(char32_t(u_foldCase(c, U_FOLD_CASE_DEFAULT)));
    }
    return result;
}

static bool isWordStart(std::u32string_view text, size_t position)
{
    return position == 0 || !u_isalnum(UChar32(text[position - 1]));
}

static bool hasWordStarting(std::u32string_view text, std::u32string_view word)
{
    for (size_t position = text.find(word); position != std::u32string_view::npos;
         position = text.find(word, position + 1)) {
        if (isWordStart(text, position))
            return true;
    }
    return false;
}

std::optional<MatchQuality> matchFolded(std::u32string_view text, std::u32string_view query)
{
    if (query.empty())
        return std::nullopt;
    if (text.starts_with(query))
        return MatchQuality::Prefix;
    if (hasWordStarting(text, query))
        return MatchQuality::WordStart;
    if (text.find(query) != std::u32string_view::npos)
        return MatchQuality::Inside;

    std::vector<std::u32string_view> words;
    for (size_t start = 0; start < query.size();) {
        const size_t end = std::min(query.find(U' ', start), query.size());
        if (end > start)
            words.push_back(query.substr(start, end - start));
        start = end + 1;
    }
    if (words.size() < 2)
        return std::nullopt;
    for (std::u32string_view word : words) {
        if (!hasWordStarting(text, word))
            return std::nullopt;
    }
    return MatchQuality::WordStart;
}

SearchQuery::SearchQuery(std::string_view query)
    : dropped(foldForSearch(query, Punctuation::Dropped))
    , spaced(foldForSearch(query, Punctuation::AsSpace))
{
}

std::optional<MatchQuality> matchText(std::string_view text, const SearchQuery &query)
{
    const std::optional<MatchQuality> dropped = matchFolded(foldForSearch(text, Punctuation::Dropped), query.dropped);
    const std::optional<MatchQuality> spaced = matchFolded(foldForSearch(text, Punctuation::AsSpace), query.spaced);
    if (!dropped)
        return spaced;
    if (!spaced)
        return dropped;
    return std::min(*dropped, *spaced);
}

} // namespace cutefish::shell
