// search_engine.cpp

#include "search_engine.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "hash_table.h"
#include "merge_sort.h"
#include "min_heap.h"
#include "text_analyzer.h"

namespace {

// A search can use at most this many different words (we track them with one bit each).
constexpr std::size_t kMaxQueryTerms = 32;

// A paper that matched, while we are still deciding if it is good enough.
struct Candidate {
    std::uint32_t paper = 0;
    double score = 0.0;
    std::uint32_t matchedMask = 0;   // bit i is set if query word i is in the paper
    std::uint32_t titleMask = 0;     // bit i is set if query word i is in the paper's title
    bool phrase = false;             // the typed words stand side by side in the paper
};

// Phrase bonus: a paper where the typed words stand next to each other, in the typed order
// ("satellite imagery"), is about that thing; a paper that merely contains both words somewhere
// ("imagery from a weather satellite") may not be. We multiply the score of such papers.
constexpr double kTitlePhraseBonus = 1.5;
constexpr double kAbstractPhraseBonus = 1.25;
constexpr std::size_t kPhrasePool = 200;   // how many of the best papers we check for the phrase

// True if `phrase` appears inside `tokens` as consecutive words.
bool containsPhrase(const std::vector<std::string>& tokens, const std::vector<std::string>& phrase) {
    if (phrase.size() < 2 || tokens.size() < phrase.size()) {
        return false;
    }
    for (std::size_t start = 0; start + phrase.size() <= tokens.size(); ++start) {
        if (tokens[start] == phrase[0] &&
            std::equal(phrase.begin(), phrase.end(), tokens.begin() + static_cast<std::ptrdiff_t>(start))) {
            return true;
        }
    }
    return false;
}

// True if `a` is a WORSE result than `b`. Equal scores: the paper that comes later in the file is worse.
// (The tie rule makes results identical on every run.)
bool isWorse(const Candidate& a, const Candidate& b) {
    if (a.score != b.score) {
        return a.score < b.score;
    }
    return a.paper > b.paper;
}

std::size_t countBits(std::uint32_t mask) {
    std::size_t bits = 0;
    for (; mask != 0; mask >>= 1) {
        bits += (mask & 1U);
    }
    return bits;
}

// Cleans the query and removes repeated words ("tumor tumor" is the same search as "tumor").
std::vector<std::string> queryTermsOf(const std::string& query) {
    std::vector<std::string> terms;
    for (std::string& term : analyze(query)) {
        if (terms.size() == kMaxQueryTerms) {
            break;
        }
        if (std::find(terms.begin(), terms.end(), term) == terms.end()) {
            terms.push_back(std::move(term));
        }
    }
    return terms;
}

bool inDomain(const Paper& paper, const std::string& domain) {
    return std::find(paper.domains.begin(), paper.domains.end(), domain) != paper.domains.end();
}

std::vector<std::string> termsInMask(const std::vector<std::string>& terms, std::uint32_t mask) {
    std::vector<std::string> found;
    for (std::size_t i = 0; i < terms.size(); ++i) {
        if ((mask >> i) & 1U) {
            found.push_back(terms[i]);
        }
    }
    return found;
}

}  // namespace

SearchEngine::SearchEngine(const std::vector<Paper>& papers, const InvertedIndex& index, RankingSettings settings)
    : papers_(papers), index_(index), settings_(settings) {
    double totalLength = 0.0;
    for (std::size_t i = 0; i < index_.paperCount(); ++i) {
        totalLength += index_.documentLength(i);
    }
    if (index_.paperCount() > 0 && totalLength > 0.0) {
        averageLength_ = totalLength / static_cast<double>(index_.paperCount());
    }
    for (std::size_t i = 0; i < papers_.size(); ++i) {
        byYear_.insert(papers_[i].year, static_cast<std::uint32_t>(i));
    }
}

SearchResult SearchEngine::search(const std::string& query, const SearchOptions& options) const {
    SearchResult result;
    result.queryTerms = queryTermsOf(query);
    const std::vector<std::string>& terms = result.queryTerms;
    if (terms.empty()) {
        return result;
    }

    // ---- Step 1: give every paper that contains at least one word its points ----
    // Plain arrays indexed by paper position. They cost O(number of papers) per search, which is
    // tiny for thousands of papers. (For millions we would use a hash table instead.)
    const std::size_t paperCount = papers_.size();
    const double totalPapers = static_cast<double>(paperCount);
    std::vector<double> points(paperCount, 0.0);
    std::vector<std::uint32_t> matchedMask(paperCount, 0);
    std::vector<std::uint32_t> titleMask(paperCount, 0);
    std::vector<std::uint32_t> touched;   // the papers that got at least one point

    for (std::size_t t = 0; t < terms.size(); ++t) {
        const std::vector<Posting>* list = index_.postings(terms[t]);
        if (list == nullptr) {
            continue;
        }
        const std::uint32_t bit = 1U << t;
        const double papersWithWord = static_cast<double>(list->size());
        // Rarity: the fewer papers have the word, the bigger this number.
        const double rarity = std::log(1.0 + (totalPapers - papersWithWord + 0.5) / (papersWithWord + 0.5));

        for (const Posting& posting : *list) {
            const std::uint32_t paper = posting.paper;
            // Mentions, where a title mention counts extra.
            const double mentions = settings_.titleBoost * posting.inTitle + posting.inAbstract;
            // Long papers need more mentions to earn the same points.
            const double lengthFactor =
                1.0 - settings_.b + settings_.b * index_.documentLength(paper) / averageLength_;
            // Diminishing returns: the result gets closer and closer to (k1 + 1) but never passes it.
            const double repeats = mentions * (settings_.k1 + 1.0) / (mentions + settings_.k1 * lengthFactor);

            if (matchedMask[paper] == 0) {
                touched.push_back(paper);
            }
            points[paper] += rarity * repeats;
            matchedMask[paper] |= bit;
            if (posting.inTitle > 0) {
                titleMask[paper] |= bit;
            }
        }
    }

    // ---- Year filter: ask the AVL tree for the papers of the chosen years ----
    // allowedYear[p] is true if paper p is inside the range. Without a range, every paper is allowed.
    const bool yearFilter = options.fromYear > 0 || options.toYear > 0;
    std::vector<bool> allowedYear;
    if (yearFilter && !byYear_.empty()) {
        allowedYear.assign(paperCount, false);
        const int lo = options.fromYear > 0 ? options.fromYear : byYear_.minKey();
        const int hi = options.toYear > 0 ? options.toYear : byYear_.maxKey();
        byYear_.forEachInRange(lo, hi, [&](int, std::uint32_t paper) { allowedYear[paper] = true; });
    }

    // ---- Phrase: the typed words in the typed order (only meaningful with 2 or more words) ----
    std::vector<std::string> phrase;
    if (terms.size() >= 2) {
        phrase = analyze(query);
        if (phrase.size() > kMaxQueryTerms) {
            phrase.resize(kMaxQueryTerms);
        }
    }
    // To give the bonus fairly we must look at more papers than we return, so a paper with the phrase
    // can climb above papers that scored a little higher on words alone.
    const std::size_t keep = phrase.size() >= 2 ? std::max(options.limit, kPhrasePool) : options.limit;

    // ---- Step 2: keep only the best `limit` papers, using a min-heap ----
    // The heap's top is the WORST of the papers kept so far. A new paper only gets in if it beats that one.
    MinHeap<Candidate, bool (*)(const Candidate&, const Candidate&)> best(isWorse);
    HashTable<std::size_t> perDomain;

    for (const std::uint32_t paper : touched) {
        const std::size_t matched = countBits(matchedMask[paper]);
        if (options.requireAllWords && matched != terms.size()) {
            continue;
        }
        if (yearFilter && !allowedYear.empty() && !allowedYear[paper]) {
            continue;                         // outside the chosen years: not counted anywhere
        }
        for (const std::string& domain : papers_[paper].domains) {
            ++perDomain.findOrInsert(domain);
        }
        ++result.matchesInAllDomains;
        if (!options.domain.empty() && !inDomain(papers_[paper], options.domain)) {
            continue;
        }
        ++result.totalMatches;

        // Coverage: matching 3 of 4 typed words keeps 3/4 of the points.
        const Candidate candidate{paper,
                                  points[paper] * static_cast<double>(matched) / static_cast<double>(terms.size()),
                                  matchedMask[paper], titleMask[paper]};
        if (best.size() < keep) {
            best.push(candidate);
        } else if (keep > 0 && isWorse(best.top(), candidate)) {
            best.replaceTop(candidate);
        }
    }

    // ---- Step 3: take the papers out of the heap (worst first) and turn them around ----
    std::vector<Candidate> ordered;
    ordered.reserve(best.size());
    while (!best.empty()) {
        ordered.push_back(best.top());
        best.pop();
    }
    std::reverse(ordered.begin(), ordered.end());   // now best first

    // ---- Step 3b: phrase bonus, then back to the best `limit` ----
    if (phrase.size() >= 2) {
        bool changed = false;
        for (Candidate& candidate : ordered) {
            if (countBits(candidate.matchedMask) != terms.size()) {
                continue;                                        // a phrase needs every word
            }
            const Paper& paper = papers_[candidate.paper];
            if (containsPhrase(analyze(paper.title), phrase)) {
                candidate.score *= kTitlePhraseBonus;
                candidate.phrase = true;
            } else if (containsPhrase(analyze(paper.abstractText), phrase)) {
                candidate.score *= kAbstractPhraseBonus;
                candidate.phrase = true;
            }
            changed = changed || candidate.phrase;
        }
        if (changed) {
            mergeSort(ordered, [](const Candidate& a, const Candidate& b) {
                return a.score != b.score ? a.score > b.score : a.paper < b.paper;
            });
        }
    }
    if (ordered.size() > options.limit) {
        ordered.resize(options.limit);
    }

    // ---- Step 4: if the user wants another order, merge sort the best papers ----
    // The sort is stable, so papers that tie (same year, say) stay in relevance order.
    if (options.sortBy == SortBy::NewestFirst) {
        mergeSort(ordered, [this](const Candidate& a, const Candidate& b) {
            return papers_[a.paper].year > papers_[b.paper].year;
        });
    } else if (options.sortBy == SortBy::MostCited) {
        mergeSort(ordered, [this](const Candidate& a, const Candidate& b) {
            return papers_[a.paper].citedBy > papers_[b.paper].citedBy;
        });
    }

    for (const Candidate& candidate : ordered) {
        SearchHit hit;
        hit.paper = candidate.paper;
        hit.score = candidate.score;
        hit.matchedTerms = termsInMask(terms, candidate.matchedMask);
        hit.titleTerms = termsInMask(terms, candidate.titleMask);
        hit.phrase = candidate.phrase;
        result.hits.push_back(std::move(hit));
    }

    perDomain.forEach([&](const std::string& domain, std::size_t count) {
        result.domainCounts.emplace_back(domain, count);
    });
    std::sort(result.domainCounts.begin(), result.domainCounts.end(),
              [](const auto& a, const auto& b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
    return result;
}
