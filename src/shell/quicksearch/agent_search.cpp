// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <algorithm>
#include <optional>

#include "base/strings.h"
#include "shell/quicksearch/agent_history.h"
#include "shell/quicksearch/search_text.h"

namespace cutefish::shell {

namespace {

constexpr size_t kExcerptLead = 24;
constexpr size_t kExcerptLength = 160;
// A single character finds nearly every conversation.
constexpr size_t kMinQueryLength = 2;

enum Rank {
    TitlePhrase,
    TitleWords,
    MessagePhrase,
    MessageWords,
};

struct Candidate {
    Rank rank;
    size_t conversation;
    size_t message = 0;
    size_t position = 0;
};

bool isAsciiAlnum(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

// Where `word` first starts a word of the folded text.
std::optional<size_t> findAtWordStart(std::string_view text, std::string_view word)
{
    for (size_t position = text.find(word); position != std::string_view::npos;
         position = text.find(word, position + 1)) {
        if (position == 0 || !isAsciiAlnum(text[position - 1]))
            return position;
    }
    return std::nullopt;
}

struct Query {
    std::string phrase;
    std::vector<std::string_view> words;
};

// The phrase's position, or the first word's when only the words are there.
std::optional<std::pair<bool, size_t>> match(std::string_view text, const Query &query)
{
    if (const std::optional<size_t> position = findAtWordStart(text, query.phrase))
        return std::make_pair(true, *position);
    if (query.words.size() < 2)
        return std::nullopt;
    std::optional<size_t> first;
    for (std::string_view word : query.words) {
        const std::optional<size_t> position = findAtWordStart(text, word);
        if (!position)
            return std::nullopt;
        if (!first || *position < *first)
            first = position;
    }
    return std::make_pair(false, *first);
}

size_t sequenceLength(unsigned char lead)
{
    if (lead >= 0xf0)
        return 4;
    if (lead >= 0xe0)
        return 3;
    if (lead >= 0xc0)
        return 2;
    return 1;
}

// The byte of `text` that the folded text's byte `foldedPosition` comes
// from; folding goes one character at a time, so it can be counted.
size_t originalPosition(std::string_view text, size_t foldedPosition)
{
    size_t folded = 0;
    size_t position = 0;
    while (position < text.size() && folded < foldedPosition) {
        const size_t length = std::min(sequenceLength(static_cast<unsigned char>(text[position])),
                                       text.size() - position);
        folded += base::strings::utf32ToUtf8(foldForSearch(text.substr(position, length), Punctuation::AsSpace))
                          .size();
        position += length;
    }
    return position;
}

std::string excerpt(std::string_view text, size_t foldedPosition)
{
    const size_t matched = originalPosition(text, foldedPosition);
    // Back a few characters, to the start of a word.
    size_t start = matched;
    size_t characters = 0;
    while (start > 0 && characters < kExcerptLead) {
        --start;
        if ((static_cast<unsigned char>(text[start]) & 0xc0) != 0x80)
            ++characters;
    }
    if (start > 0) {
        const size_t space = text.substr(start, matched - start).find_first_of(" \n\t");
        if (space != std::string_view::npos)
            start += space + 1;
    }
    // Without the Markdown marks agents write, which read as noise on one line.
    std::string plain;
    for (char c : text.substr(start)) {
        if (c != '*' && c != '`' && c != '#')
            plain += c;
    }
    const std::string line = singleLine(plain, kExcerptLength);
    return start > 0 ? "…" + line : line;
}

} // namespace

std::vector<AgentSearchHit> searchConversations(const AgentConversations &conversations, std::string_view query,
                                                size_t limit)
{
    Query folded;
    const std::string spaced = base::strings::utf32ToUtf8(foldForSearch(query, Punctuation::AsSpace));
    for (std::string_view word : base::strings::splitViews(spaced, ' ')) {
        if (!word.empty())
            folded.words.push_back(word);
    }
    if (folded.words.empty())
        return {};
    for (std::string_view word : folded.words) {
        if (!folded.phrase.empty())
            folded.phrase += ' ';
        folded.phrase += word;
    }
    if (base::strings::utf8ToUtf32(folded.phrase).size() < kMinQueryLength)
        return {};

    std::vector<Candidate> candidates;
    for (size_t index = 0; index < conversations.size(); ++index) {
        const AgentConversation &conversation = *conversations[index];
        if (const auto found = match(conversation.foldedTitle, folded)) {
            candidates.push_back({found->first ? TitlePhrase : TitleWords, index});
            continue;
        }
        std::optional<Candidate> best;
        for (size_t message = 0; message < conversation.messages.size(); ++message) {
            const auto found = match(conversation.messages[message].folded, folded);
            if (!found)
                continue;
            if (found->first) {
                best = Candidate {MessagePhrase, index, message, found->second};
                break;
            }
            if (!best)
                best = Candidate {MessageWords, index, message, found->second};
        }
        if (best)
            candidates.push_back(*best);
    }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Candidate &a, const Candidate &b) { return a.rank < b.rank; });

    std::vector<AgentSearchHit> hits;
    for (size_t i = 0; i < candidates.size() && i < limit; ++i) {
        const Candidate &candidate = candidates[i];
        const std::shared_ptr<const AgentConversation> &conversation = conversations[candidate.conversation];
        AgentSearchHit hit {conversation, {}};
        if (candidate.rank == MessagePhrase || candidate.rank == MessageWords)
            hit.excerpt = excerpt(conversation->messages[candidate.message].text, candidate.position);
        hits.push_back(std::move(hit));
    }
    return hits;
}

} // namespace cutefish::shell
