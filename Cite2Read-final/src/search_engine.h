// search_engine.h
// The search: takes what the user typed and returns the best papers, best first.
//
// HOW A PAPER GETS ITS SCORE (the ideas, no formulas)
//   For every word the user typed, the paper earns points. How many points depends on 3 things:
//     1. RARITY    : a rare word is worth more. "satellite" (in 10% of papers) says a lot,
//                    "data" (in 48% of papers) says almost nothing.
//     2. REPEATS   : more mentions earn more points, but with diminishing returns.
//                    The 10th mention is worth much less than the 2nd.
//     3. LENGTH    : a very long abstract mentions many words by chance, so we lower its points a bit.
//   A word in the TITLE counts like several mentions in the abstract.
//   Finally, a paper that has 3 of the 4 typed words keeps 75% of its points (coverage).
//   This recipe is called BM25. It is the standard way to rank text and is what many search engines
//   still use under the hood.
//
// WHERE OUR DATA STRUCTURES WORK
//   word index (hash table)  : finds the papers for each word without reading all papers
//   min-heap                 : keeps only the best `limit` papers, without sorting everything
//                              O(n log k) for n matching papers and k = limit
//   merge sort               : lets the user re-sort those best papers by year or citations
//   hash table (counting)    : counts matching papers per domain
//   phrase bonus             : papers where the typed words stand side by side score higher
//   AVL tree                 : year -> papers, so "only 2020 to 2024" walks just those years

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "avl_tree.h"
#include "inverted_index.h"
#include "paper.h"

// The knobs of the ranking. Change them and run again to see what each one does.
struct RankingSettings {
    double k1 = 1.2;          // how quickly extra repeats of a word stop helping (higher = repeats matter longer)
    double b = 0.75;          // how much long papers are penalised (0 = not at all, 1 = fully)
    double titleBoost = 3.0;  // one word in the title counts like this many in the abstract
};

enum class SortBy {
    Relevance,    // best score first (the default)
    NewestFirst,  // by year, newest first
    MostCited,    // by real-world citation count, highest first
};

struct SearchOptions {
    std::size_t limit = 10;          // how many papers to return
    SortBy sortBy = SortBy::Relevance;
    std::string domain;              // "" means all domains, or a label like "cs"
    bool requireAllWords = false;    // true: a paper must contain EVERY typed word
    int fromYear = 0;                // 0 means "no lower limit"
    int toYear = 0;                  // 0 means "no upper limit"
};

struct SearchHit {
    std::uint32_t paper = 0;                 // position in the papers vector
    double score = 0.0;
    std::vector<std::string> matchedTerms;   // the typed words found in this paper
    std::vector<std::string> titleTerms;     // the ones found in its title
    bool phrase = false;                     // the typed words stand next to each other, in order (a "phrase")
};

struct SearchResult {
    std::vector<std::string> queryTerms;     // the words after cleaning (what we really searched for)
    std::size_t totalMatches = 0;            // all papers that matched (after the domain filter)
    std::size_t matchesInAllDomains = 0;     // the same count, but BEFORE the domain filter
    std::vector<SearchHit> hits;             // the best `limit` of them
    // How many matching papers each domain has. Counted BEFORE the domain filter, so the screen can
    // show "Computer Science 160, Medicine 3" even while one domain is selected. Biggest first.
    std::vector<std::pair<std::string, std::size_t>> domainCounts;
};

class SearchEngine {
public:
    // `papers` and `index` must stay alive as long as the engine is used (we keep references).
    SearchEngine(const std::vector<Paper>& papers, const InvertedIndex& index, RankingSettings settings = {});

    SearchResult search(const std::string& query, const SearchOptions& options = {}) const;

private:
    const std::vector<Paper>& papers_;
    const InvertedIndex& index_;
    RankingSettings settings_;
    double averageLength_ = 1.0;   // average number of words per paper
    AvlTree<int, std::uint32_t> byYear_;   // year -> the papers of that year
};
