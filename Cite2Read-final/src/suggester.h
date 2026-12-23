// suggester.h
// Two helpers for the search box, both built from the list of words in the index:
//
//   AUTOCOMPLETE   : you typed "tum"  ->  tumor, tumour, tumble ...   (uses the trie)
//   DID YOU MEAN   : you typed "satelite" -> satellite                (uses edit distance)
//
// HOW "DID YOU MEAN" DECIDES
//   A typed word is suspicious if the collection does not know it (0 papers), or knows it in
//   very few papers (3 or fewer) while a word that is only a small edit away appears in far more
//   papers (30 times as many or more). That second rule catches typos that are also rare real
//   words, but it leaves correct spellings alone: "tumour" in 200 papers is never "corrected".
//   Among the close words we take the smallest edit distance, then the word in the most papers.
//   "Close" means at most 1 edit for short words (4 letters or fewer) and at most 2 for longer ones.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "inverted_index.h"
#include "trie.h"

struct WordSuggestion {
    std::string word;
    std::uint32_t papers = 0;   // how many papers contain the word
    int distance = 0;           // edit distance from what was typed (0 for autocomplete)
};

class Suggester {
public:
    // Reads every word of the index (they are already cleaned by the text analyzer).
    explicit Suggester(const InvertedIndex& index);

    // The `limit` most common words that start with `prefix` (lowercase it first).
    std::vector<WordSuggestion> complete(const std::string& prefix, std::size_t limit) const;

    // The best spelling fix for `word`, or an empty word if it should be left alone.
    WordSuggestion fix(const std::string& word) const;

    std::size_t vocabularySize() const { return words_.size(); }

private:
    struct Entry {
        std::string word;
        std::uint32_t papers = 0;
    };
    std::vector<Entry> words_;
    Trie trie_;
};
