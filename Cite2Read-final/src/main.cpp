// main.cpp
// Step 7: load papers.tsv, then use our own hash table to find papers by id.

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iomanip>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "hash_table.h"
#include "inverted_index.h"
#include "loader.h"
#include "search_engine.h"

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

// CMake gives us the real path of the data folder (see CMakeLists.txt).
#ifndef DATA_DIR
#define DATA_DIR "data"
#endif

namespace {

using Clock = std::chrono::steady_clock;

long long microsSince(Clock::time_point start) {
    return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
}

void printSummary(const std::vector<Paper>& papers, int skippedLines, long long loadMicros) {
    std::size_t links = 0;
    std::size_t authorSlots = 0;
    for (const Paper& paper : papers) {
        links += paper.refs.size();
        authorSlots += paper.authors.size();
    }
    const auto [oldest, newest] = std::minmax_element(
        papers.begin(), papers.end(),
        [](const Paper& a, const Paper& b) { return a.year < b.year; });

    // How many papers per domain? (A paper in two domains is counted in both.)
    HashTable<std::size_t> perDomain;
    for (const Paper& paper : papers) {
        for (const std::string& domain : paper.domains) {
            ++perDomain.findOrInsert(domain);
        }
    }
    std::vector<std::pair<std::string, std::size_t>> domainCounts;
    perDomain.forEach([&](const std::string& domain, std::size_t count) { domainCounts.emplace_back(domain, count); });
    std::sort(domainCounts.begin(), domainCounts.end());

    std::cout << "Papers loaded  : " << papers.size() << "\n"
              << "Lines skipped  : " << skippedLines << "\n"
              << "Citation links : " << links << "\n"
              << "Author entries : " << authorSlots << "\n"
              << "Years          : " << oldest->year << " to " << newest->year << "\n"
              << "Load time      : " << loadMicros / 1000 << " ms\n";
    if (!domainCounts.empty()) {
        std::cout << "Domains        :";
        for (const auto& [domain, count] : domainCounts) {
            std::cout << " " << domain << "=" << count;
        }
        std::cout << "\n";
    }
}

// The slow way: look at papers one by one until the id matches. O(n).
const Paper* findByScan(const std::vector<Paper>& papers, const std::string& id) {
    for (const Paper& paper : papers) {
        if (paper.id == id) {
            return &paper;
        }
    }
    return nullptr;
}

void demoHashTable(const std::vector<Paper>& papers) {
    // Build the table: paper id -> position of that paper in the vector.
    HashTable<std::size_t> indexById;
    std::size_t duplicates = 0;
    const auto buildStart = Clock::now();
    for (std::size_t i = 0; i < papers.size(); ++i) {
        if (!indexById.insert(papers[i].id, i)) {
            ++duplicates;
        }
    }
    const long long buildMicros = microsSince(buildStart);

    std::cout << "\n--- Hash table (paper id -> position) ---\n"
              << "Entries        : " << indexById.size() << "\n"
              << "Duplicate ids  : " << duplicates << "\n"
              << "Buckets        : " << indexById.bucketCount() << "\n"
              << "Load factor    : " << indexById.loadFactor() << "\n"
              << "Longest chain  : " << indexById.longestChain() << "\n"
              << "Build time     : " << buildMicros << " microseconds\n";

    // Look up a paper by id.
    const std::string wanted = "W2163605009";
    if (const std::size_t* position = indexById.find(wanted)) {
        const Paper& paper = papers[*position];
        std::cout << "\nFound " << wanted << ":\n"
                  << "  " << paper.title << " (" << paper.year << ")\n"
                  << "  cites " << paper.refs.size() << " papers inside this collection\n";
    } else {
        std::cout << "\n" << wanted << " is not in this collection\n";
    }
    std::cout << "Lookup of W0 (does not exist): "
              << (indexById.contains("W0") ? "found?!" : "not found, as expected") << "\n";

    // A small race: look up the last 2000 papers by id, with the table and with a plain scan.
    // The last papers are the worst case for the scan, because it must walk the whole list.
    const std::size_t queries = std::min<std::size_t>(2000, papers.size());
    std::vector<std::string> ids;
    for (std::size_t i = papers.size() - queries; i < papers.size(); ++i) {
        ids.push_back(papers[i].id);
    }

    long long checksum = 0;  // we use the results, so the compiler cannot skip the work
    const auto tableStart = Clock::now();
    for (const std::string& id : ids) {
        checksum += papers[*indexById.find(id)].year;
    }
    const long long tableMicros = microsSince(tableStart);

    const auto scanStart = Clock::now();
    for (const std::string& id : ids) {
        checksum += findByScan(papers, id)->year;
    }
    const long long scanMicros = microsSince(scanStart);

    std::cout << "\n" << queries << " lookups by id:\n"
              << "  hash table  : " << tableMicros << " microseconds\n"
              << "  plain scan  : " << scanMicros << " microseconds\n"
              << "  (checksum " << checksum << ", ignore it)\n";
}

void demoIndex(const std::vector<Paper>& papers, InvertedIndex& index) {
    const auto buildStart = Clock::now();
    index.build(papers);
    const long long buildMicros = microsSince(buildStart);

    std::cout << "\n--- Word index (word -> papers that contain it) ---\n"
              << "Different words : " << index.vocabularySize() << "\n"
              << "Postings        : " << index.postingCount() << "  (one per word per paper)\n"
              << "Build time      : " << buildMicros / 1000 << " ms\n";

    // The 10 words that appear in the most papers.
    std::vector<std::pair<std::size_t, std::string>> common;
    index.forEachTerm([&](const std::string& term, const std::vector<Posting>& list) {
        common.emplace_back(list.size(), term);
    });
    const std::size_t shown = std::min<std::size_t>(10, common.size());
    std::partial_sort(common.begin(), common.begin() + static_cast<std::ptrdiff_t>(shown), common.end(),
                      [](const auto& a, const auto& b) {
                          return a.first != b.first ? a.first > b.first : a.second < b.second;
                      });
    std::cout << "Most common words (in how many papers):\n";
    for (std::size_t i = 0; i < shown; ++i) {
        std::cout << "    " << common[i].second << " : " << common[i].first << "\n";
    }

}

// Runs one search and prints the best papers, with the reason for each.
void showSearch(const std::vector<Paper>& papers, const SearchEngine& engine, const std::string& query,
                const SearchOptions& options, const std::string& note) {
    const auto start = Clock::now();
    const SearchResult result = engine.search(query, options);
    const long long micros = microsSince(start);

    std::cout << "\nSearch \"" << query << "\"" << note << " -> " << result.totalMatches << " papers, "
              << micros << " microseconds\n";
    if (!result.domainCounts.empty()) {
        std::cout << "  by domain:";
        for (const auto& [domain, count] : result.domainCounts) {
            std::cout << " " << domain << "=" << count;
        }
        std::cout << "\n";
    }
    int rank = 1;
    for (const SearchHit& hit : result.hits) {
        const Paper& paper = papers[hit.paper];
        std::cout << "  " << rank++ << ". [" << std::fixed << std::setprecision(2) << hit.score << "] "
                  << paper.title << " (" << paper.year << ")\n"
                  << "       matched:";
        for (const std::string& term : hit.matchedTerms) {
            std::cout << " " << term;
        }
        std::cout << "  | in title:";
        for (const std::string& term : hit.titleTerms) {
            std::cout << " " << term;
        }
        std::cout << "\n";
    }
}

void demoSearch(const std::vector<Paper>& papers, const InvertedIndex& index) {
    const SearchEngine engine(papers, index);
    std::cout << "\n--- Ranked search (best papers first) ---";

    SearchOptions top5;
    top5.limit = 5;
    showSearch(papers, engine, "satellite", top5, "");
    showSearch(papers, engine, "tumor brain", top5, "");

    SearchOptions top3;
    top3.limit = 3;
    showSearch(papers, engine, "transformer", top3, "");
    SearchOptions onlyRemoteSensing = top3;
    onlyRemoteSensing.domain = "rs";
    showSearch(papers, engine, "transformer", onlyRemoteSensing, " (domain rs only)");

    SearchOptions allWords = top3;
    allWords.requireAllWords = true;
    showSearch(papers, engine, "deep learning remote sensing", allWords, " (all words required)");

    SearchOptions newest = top3;
    newest.sortBy = SortBy::NewestFirst;
    showSearch(papers, engine, "tumor", newest, " (best 3, newest first)");
}

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);  // so titles with special letters print correctly
#endif

    // You can pass another file as the first argument. Otherwise we use data/papers.tsv.
    const std::string path = (argc > 1) ? argv[1] : std::string(DATA_DIR) + "/papers.tsv";

    try {
        const auto loadStart = Clock::now();
        const LoadResult loaded = loadPapers(path);
        const long long loadMicros = microsSince(loadStart);

        if (loaded.papers.empty()) {
            std::cout << "No papers found in " << path << "\n";
            return 1;
        }
        std::cout << "File           : " << path << "\n";
        printSummary(loaded.papers, loaded.skippedLines, loadMicros);
        demoHashTable(loaded.papers);
        InvertedIndex index;
        demoIndex(loaded.papers, index);
        demoSearch(loaded.papers, index);
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << "\n";
        return 1;
    }
    return 0;
}
