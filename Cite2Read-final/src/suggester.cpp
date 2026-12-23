// suggester.cpp

#include "suggester.h"

#include "edit_distance.h"

namespace {

constexpr std::uint32_t kRareWord = 3;          // "few papers"
constexpr std::uint32_t kMuchCommoner = 30;     // "many times more papers"
constexpr std::size_t kShortestFixableWord = 3; // letters; shorter words are left alone

}  // namespace

Suggester::Suggester(const InvertedIndex& index) {
    words_.reserve(index.vocabularySize());
    index.forEachTerm([&](const std::string& word, const std::vector<Posting>& list) {
        words_.push_back({word, static_cast<std::uint32_t>(list.size())});
    });
    for (const Entry& entry : words_) {
        trie_.insert(entry.word, entry.papers);
    }
}

std::vector<WordSuggestion> Suggester::complete(const std::string& prefix, std::size_t limit) const {
    std::vector<WordSuggestion> found;
    if (prefix.empty()) {
        return found;
    }
    std::vector<Completion> completions = trie_.complete(prefix, limit);
    if (completions.empty() && prefix.size() > 1 && prefix.back() == 's') {
        // The analyzer folds "tumors" to "tumor", so the trie only knows the folded form.
        completions = trie_.complete(prefix.substr(0, prefix.size() - 1), limit);
    }
    for (const Completion& completion : completions) {
        found.push_back({completion.word, completion.weight, 0});
    }
    return found;
}

WordSuggestion Suggester::fix(const std::string& word) const {
    WordSuggestion none;
    const std::size_t letters = toLetters(word).size();
    if (letters < kShortestFixableWord) {
        return none;
    }
    const std::uint32_t typedPapers = trie_.weightOf(word);
    if (typedPapers > kRareWord) {
        return none;                                    // a well-known word: never "fix" it
    }
    const int maxDistance = letters <= 4 ? 1 : 2;

    WordSuggestion best;
    for (const Entry& entry : words_) {
        if (entry.word == word) {
            continue;
        }
        // A word that is no more common than the typed one is no help (and is never the fix).
        if (typedPapers == 0 ? entry.papers < 2 : entry.papers < typedPapers * kMuchCommoner) {
            continue;
        }
        const int distance = editDistance(word, entry.word, maxDistance);
        if (distance > maxDistance) {
            continue;
        }
        const bool better = best.word.empty() || distance < best.distance ||
                            (distance == best.distance && entry.papers > best.papers) ||
                            (distance == best.distance && entry.papers == best.papers && entry.word < best.word);
        if (better) {
            best = {entry.word, entry.papers, distance};
        }
    }
    return best;
}
