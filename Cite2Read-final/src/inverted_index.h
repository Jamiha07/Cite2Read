// inverted_index.h
// The word index: for every word, the list of papers that contain it.
//
//   "tumor"  ->  paper 4, paper 17, paper 90, ...
//   "satellite" -> paper 2, paper 17, ...
//
// WHY: without it, a search must read all 7,664 abstracts for every query.
// With it, a search reads only the lists of the words typed. This is the same idea as
// the index at the back of a book.
//
// SPEED (n = papers, m = length of the list for a word)
//   build                    : O(total words in all titles and abstracts)
//   postings(word)           : O(1) on average (it is a hash table lookup)
//   papersContainingAll(...) : O(sum of the list lengths), using sorted lists

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "hash_table.h"
#include "paper.h"

// One entry of a word's list: "this word is in paper number `paper`, this many times".
// We keep title and abstract counts apart, so ranking can later give the title more weight.
struct Posting {
    std::uint32_t paper = 0;       // position of the paper in the papers vector
    std::uint32_t inTitle = 0;
    std::uint32_t inAbstract = 0;
};

class InvertedIndex {
public:
    // Reads every title and abstract. Safe to call again: it starts fresh.
    void build(const std::vector<Paper>& papers);

    // The list for one word, or nullptr if no paper has it. The word must already have gone
    // through analyze() (lowercase, plural folded). The list is sorted by paper position.
    const std::vector<Posting>* postings(const std::string& term) const { return table_.find(term); }

    // In how many papers does the word appear? (0 if unknown.) Used later for ranking.
    std::size_t documentFrequency(const std::string& term) const;

    // Papers that contain ALL the given words (an AND search), sorted by position.
    // Empty if any word is unknown or the list of words is empty.
    std::vector<std::uint32_t> papersContainingAll(const std::vector<std::string>& terms) const;

    std::size_t paperCount() const { return documentLengths_.size(); }
    std::size_t vocabularySize() const { return table_.size(); }   // different words
    std::size_t postingCount() const { return postingCount_; }     // (word, paper) pairs

    // How many words (after cleaning) paper number `paper` has, title and abstract together.
    std::uint32_t documentLength(std::size_t paper) const { return documentLengths_[paper]; }

    // Calls action(word, list) for every word. The order is not defined.
    template <typename Action>
    void forEachTerm(Action action) const {
        table_.forEach(action);
    }

private:
    void addText(std::uint32_t paper, const std::string& text, bool isTitle);

    HashTable<std::vector<Posting>> table_;
    std::vector<std::uint32_t> documentLengths_;
    std::size_t postingCount_ = 0;
};
