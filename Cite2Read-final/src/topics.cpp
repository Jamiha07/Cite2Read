// topics.cpp

#include "topics.h"

#include <algorithm>
#include <cmath>

#include "merge_sort.h"

namespace {

constexpr double kLeastShareInField = 0.01;   // a topic word is in at least 1 percent of the field's papers
constexpr std::uint32_t kLeastPapers = 10;
constexpr double kMostShareInField = 0.60;    // ... and not in nearly all of them (too general)
constexpr double kLeastLift = 2.0;
constexpr std::size_t kShortestWord = 4;
// Authors state their topic in the TITLE. Words like "conclusion", "background" or "funded" organise an
// abstract but are never in a title, so they are not topics. A topic word must be in the title of at
// least this share of the papers that contain it.
constexpr double kLeastTitleShare = 0.05;
constexpr std::size_t kLeastTitlePapers = 3;

struct Candidate {
    std::string word;
    std::uint32_t papers = 0;
    double score = 0.0;
};

bool allDigits(const std::string& word) {
    return std::all_of(word.begin(), word.end(), [](unsigned char c) { return c >= '0' && c <= '9'; });
}

}  // namespace

std::vector<DomainTopics> buildTopics(const std::vector<Paper>& papers, const InvertedIndex& index,
                                      std::size_t perDomain) {
    std::vector<DomainTopics> topics;
    if (papers.empty() || perDomain == 0) {
        return topics;
    }

    // The fields that exist, in alphabetical order, and for every paper the numbers of its fields.
    std::vector<std::string> names;
    for (const Paper& paper : papers) {
        for (const std::string& domain : paper.domains) {
            if (std::find(names.begin(), names.end(), domain) == names.end()) {
                names.push_back(domain);
            }
        }
    }
    std::sort(names.begin(), names.end());
    std::vector<std::vector<std::size_t>> fieldsOfPaper(papers.size());
    std::vector<std::size_t> papersInField(names.size(), 0);
    for (std::size_t p = 0; p < papers.size(); ++p) {
        for (const std::string& domain : papers[p].domains) {
            const std::size_t d = static_cast<std::size_t>(std::find(names.begin(), names.end(), domain) - names.begin());
            fieldsOfPaper[p].push_back(d);
            ++papersInField[d];
        }
    }
    if (names.empty()) {
        return topics;
    }

    // ---- One pass over the index: for each word, count its papers per field ----
    std::vector<std::vector<Candidate>> candidates(names.size());
    const double paperCount = static_cast<double>(papers.size());
    std::vector<std::uint32_t> counts(names.size(), 0);

    index.forEachTerm([&](const std::string& word, const std::vector<Posting>& list) {
        if (word.size() < kShortestWord || allDigits(word)) {
            return;
        }
        std::size_t inTitles = 0;
        for (const Posting& posting : list) {
            if (posting.inTitle > 0) {
                ++inTitles;
            }
        }
        if (inTitles < kLeastTitlePapers || inTitles < kLeastTitleShare * static_cast<double>(list.size())) {
            return;
        }
        std::fill(counts.begin(), counts.end(), 0U);
        for (const Posting& posting : list) {
            if (posting.paper < fieldsOfPaper.size()) {
                for (const std::size_t d : fieldsOfPaper[posting.paper]) {
                    ++counts[d];
                }
            }
        }
        const double shareInCollection = static_cast<double>(list.size()) / paperCount;
        for (std::size_t d = 0; d < names.size(); ++d) {
            if (counts[d] < kLeastPapers || papersInField[d] == 0) {
                continue;
            }
            const double shareInField = counts[d] / static_cast<double>(papersInField[d]);
            if (shareInField < kLeastShareInField || shareInField > kMostShareInField) {
                continue;
            }
            const double lift = shareInField / shareInCollection;
            if (lift < kLeastLift) {
                continue;
            }
            candidates[d].push_back({word, counts[d], shareInField * std::log(lift)});
        }
    });

    for (std::size_t d = 0; d < names.size(); ++d) {
        mergeSort(candidates[d], [](const Candidate& a, const Candidate& b) {
            return a.score != b.score ? a.score > b.score : a.word < b.word;
        });
        DomainTopics entry;
        entry.domain = names[d];
        entry.paperCount = papersInField[d];
        for (std::size_t i = 0; i < candidates[d].size() && i < perDomain; ++i) {
            entry.words.push_back({candidates[d][i].word, candidates[d][i].papers});
        }
        topics.push_back(std::move(entry));
    }
    return topics;
}
