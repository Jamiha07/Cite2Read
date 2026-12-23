// narrow_by.cpp

#include "narrow_by.h"

#include <algorithm>
#include <cmath>

#include "hash_table.h"
#include "merge_sort.h"
#include "text_analyzer.h"

namespace {

constexpr std::uint32_t kLeastPapers = 3;      // a word must be in at least this many results
constexpr double kLeastShare = 0.05;           // ... and in at least 5 percent of them
constexpr double kMostShare = 0.80;            // a word in nearly every result cannot narrow anything
constexpr double kLeastLift = 3.0;             // ... and be at least 3 times more common there than overall
constexpr std::size_t kShortestWord = 3;
// Like in the topic browser: a word that is almost never in a title ("proposed", "art") does not name a
// topic, so it is a poor way to narrow a search.
constexpr double kLeastTitleShare = 0.05;
constexpr std::size_t kLeastTitlePapers = 3;

bool allDigits(const std::string& word) {
    return std::all_of(word.begin(), word.end(), [](unsigned char c) { return c >= '0' && c <= '9'; });
}

struct Candidate {
    NarrowWord word;
    double score = 0.0;
};

}  // namespace

std::vector<NarrowWord> suggestNarrowWords(const std::vector<Paper>& papers, const InvertedIndex& index,
                                           const std::vector<std::uint32_t>& results,
                                           const std::vector<std::string>& queryTerms, std::size_t limit) {
    std::vector<NarrowWord> suggestions;
    if (results.empty() || limit == 0 || papers.empty()) {
        return suggestions;
    }

    // ---- Count, for every word, in how many of the results it appears ----
    HashTable<std::uint32_t> inResults;
    for (const std::uint32_t paper : results) {
        if (paper >= papers.size()) {
            continue;
        }
        std::vector<std::string> words = analyze(papers[paper].title);
        for (std::string& word : analyze(papers[paper].abstractText)) {
            words.push_back(std::move(word));
        }
        // A word counts once per paper, however often it is repeated.
        std::sort(words.begin(), words.end());
        words.erase(std::unique(words.begin(), words.end()), words.end());
        for (const std::string& word : words) {
            ++inResults.findOrInsert(word);
        }
    }

    // ---- Keep the words that are common in the results AND special to them ----
    const double resultCount = static_cast<double>(results.size());
    const double paperCount = static_cast<double>(papers.size());
    const std::uint32_t leastPapers =
        std::max(kLeastPapers, static_cast<std::uint32_t>(std::ceil(kLeastShare * resultCount)));

    std::vector<Candidate> candidates;
    inResults.forEach([&](const std::string& word, std::uint32_t count) {
        if (count < leastPapers || word.size() < kShortestWord || allDigits(word)) {
            return;
        }
        if (std::find(queryTerms.begin(), queryTerms.end(), word) != queryTerms.end()) {
            return;
        }
        const std::vector<Posting>* list = index.postings(word);
        if (list == nullptr || list->empty()) {
            return;
        }
        std::size_t inTitles = 0;
        for (const Posting& posting : *list) {
            if (posting.inTitle > 0) {
                ++inTitles;
            }
        }
        if (inTitles < kLeastTitlePapers || inTitles < kLeastTitleShare * static_cast<double>(list->size())) {
            return;
        }
        const double shareInResults = count / resultCount;
        if (shareInResults > kMostShare) {
            return;
        }
        const double shareInCollection = static_cast<double>(list->size()) / paperCount;
        const double lift = shareInResults / shareInCollection;
        if (lift < kLeastLift) {
            return;
        }
        Candidate candidate;
        candidate.word = {word, count, static_cast<std::uint32_t>(list->size()), lift};
        candidate.score = shareInResults * std::log(lift);
        candidates.push_back(std::move(candidate));
    });

    // The hash table has no fixed order, so equal scores are ordered by the word itself:
    // the same search always gives the same suggestions.
    mergeSort(candidates, [](const Candidate& a, const Candidate& b) {
        return a.score != b.score ? a.score > b.score : a.word.word < b.word.word;
    });
    for (std::size_t i = 0; i < candidates.size() && i < limit; ++i) {
        suggestions.push_back(std::move(candidates[i].word));
    }
    return suggestions;
}
