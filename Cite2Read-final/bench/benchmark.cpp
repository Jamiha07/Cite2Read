// benchmark.cpp
// Measures how fast our own data structures are, next to the standard C++ ones, on the real collection.
//
// HOW TO READ THE NUMBERS HONESTLY
//   * Run this in RELEASE mode. A Debug build is many times slower and says nothing about the design.
//     (The program prints a warning when it was built without optimisation.)
//   * Every measurement is repeated and the MEDIAN is reported, so one slow moment does not decide it.
//   * Every comparison also checks that both sides give the SAME answer. A fast wrong answer is no result.
//   * The standard library is written and tuned by experts. Our own versions are written to be understood
//     and to be correct, so they are often equal or somewhat slower. That is an honest result, not a failure.
//     What matters is the SHAPE: the index beating a scan by a huge factor, the heap beating a full sort when
//     only a few results are needed, the AVL tree staying fast as the data grows.
//
// Usage: cite2read_bench [path/to/papers.tsv] [path/for/results.txt]

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <queue>
#include <random>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "author_graph.h"
#include "avl_tree.h"
#include "citation_graph.h"
#include "hash_table.h"
#include "inverted_index.h"
#include "loader.h"
#include "merge_sort.h"
#include "min_heap.h"
#include "pagerank.h"
#include "reading_order.h"
#include "search_engine.h"
#include "suggester.h"
#include "text_analyzer.h"
#include "topics.h"

namespace {

using Clock = std::chrono::steady_clock;

std::ostringstream g_report;                 // everything we print is also saved to the results file
volatile std::uint64_t g_sink = 0;           // stops the compiler from deleting work whose result is unused

void say(const std::string& line = "") {
    std::cout << line << "\n";
    g_report << line << "\n";
}

double microsSince(Clock::time_point start) {
    return std::chrono::duration<double, std::micro>(Clock::now() - start).count();
}

// Runs `work` several times and returns the MEDIAN time in microseconds.
template <typename Work>
double medianMicros(int repeats, Work work) {
    std::vector<double> times;
    for (int i = 0; i < repeats; ++i) {
        const Clock::time_point start = Clock::now();
        work();
        times.push_back(microsSince(start));
    }
    std::sort(times.begin(), times.end());
    return times[times.size() / 2];
}

std::string fmtTime(double micros) {
    std::ostringstream out;
    out << std::fixed;
    if (micros >= 1e6) out << std::setprecision(2) << micros / 1e6 << " s";
    else if (micros >= 1e3) out << std::setprecision(2) << micros / 1e3 << " ms";
    else out << std::setprecision(2) << micros << " us";
    return out.str();
}

std::string fmtRatio(double slower, double faster) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(1) << slower / faster << "x";
    return out.str();
}

void row(const std::string& name, const std::string& time, const std::string& note = "") {
    std::ostringstream line;
    line << "  " << std::left << std::setw(46) << name << std::right << std::setw(12) << time;
    if (!note.empty()) line << "   " << note;
    say(line.str());
}

void heading(const std::string& title) {
    say();
    say("=== " + title + " ===");
}

std::size_t g_problems = 0;
void check(bool ok, const std::string& what) {
    if (!ok) {
        ++g_problems;
        say("  !! CHECK FAILED: " + what);
    }
}

// ---------------------------------------------------------------------------------------------

// 1. How long does each structure take to build? (One run each: these happen once, at start-up.)
void benchStartup(const std::vector<Paper>& papers) {
    heading("1. Start-up: how long each structure takes to build (one run each)");
    InvertedIndex index;
    row("inverted index", fmtTime(medianMicros(1, [&] { index.build(papers); })));
    std::unique_ptr<SearchEngine> engine;
    row("search engine (+ AVL year tree)", fmtTime(medianMicros(1, [&] { engine = std::make_unique<SearchEngine>(papers, index); })));
    std::unique_ptr<CitationGraph> graph;
    row("citation graph", fmtTime(medianMicros(1, [&] { graph = std::make_unique<CitationGraph>(papers); })));
    PageRankResult rank;
    const double rankTime = medianMicros(1, [&] { rank = computePageRank(*graph); });
    row("PageRank", fmtTime(rankTime), std::to_string(rank.rounds) + " rounds");
    std::unique_ptr<Suggester> suggester;
    row("autocomplete trie", fmtTime(medianMicros(1, [&] { suggester = std::make_unique<Suggester>(index); })));
    std::vector<DomainTopics> topics;
    row("topic browser", fmtTime(medianMicros(1, [&] { topics = buildTopics(papers, index, 24); })));
    std::unique_ptr<AuthorGraph> authors;
    const double authorTime = medianMicros(1, [&] { authors = std::make_unique<AuthorGraph>(papers); });
    row("author graph", fmtTime(authorTime), std::to_string(authors->authorCount()) + " authors");
    g_sink += rank.rounds + topics.size() + suggester->vocabularySize();
}

// ---------------------------------------------------------------------------------------------

// Which papers contain ALL the words? Our way: look up each word's list in the index and join the lists.
std::vector<std::uint32_t> indexAnd(const InvertedIndex& index, const std::vector<std::string>& words) {
    std::vector<const std::vector<Posting>*> lists;
    for (const std::string& word : words) {
        const std::vector<Posting>* list = index.postings(word);
        if (list == nullptr) return {};
        lists.push_back(list);
    }
    std::sort(lists.begin(), lists.end(), [](auto* a, auto* b) { return a->size() < b->size(); });   // shortest first
    std::vector<std::uint32_t> found;
    for (const Posting& posting : *lists[0]) found.push_back(posting.paper);
    for (std::size_t i = 1; i < lists.size() && !found.empty(); ++i) {
        std::vector<std::uint32_t> kept;
        std::size_t at = 0;
        for (const std::uint32_t paper : found) {
            while (at < lists[i]->size() && (*lists[i])[at].paper < paper) ++at;
            if (at < lists[i]->size() && (*lists[i])[at].paper == paper) kept.push_back(paper);
        }
        found.swap(kept);
    }
    return found;
}

void benchSearch(const std::vector<Paper>& papers) {
    heading("2. Finding papers that contain two given words (the inverted index)");
    InvertedIndex index;
    index.build(papers);
    SearchEngine engine(papers, index);

    // Prepared words of every paper, sorted, so the "scan" baseline is a decent one (binary search per paper).
    std::vector<std::vector<std::string>> words(papers.size());
    for (std::size_t p = 0; p < papers.size(); ++p) {
        words[p] = analyze(papers[p].title);
        for (std::string& w : analyze(papers[p].abstractText)) words[p].push_back(std::move(w));
        std::sort(words[p].begin(), words[p].end());
        words[p].erase(std::unique(words[p].begin(), words[p].end()), words[p].end());
    }

    // 200 two-word queries taken from real papers, so every query has at least one match.
    std::mt19937 random(1);
    std::vector<std::vector<std::string>> queries;
    while (queries.size() < 200) {
        const std::vector<std::string>& pool = words[random() % papers.size()];
        if (pool.size() < 2) continue;
        const std::string& a = pool[random() % pool.size()];
        const std::string& b = pool[random() % pool.size()];
        if (a == b || a.size() < 3 || b.size() < 3) continue;
        // The search cleans typed words the same way the text was cleaned. Use only words that the cleaning
        // leaves unchanged (a few, like "others" -> "other", would be cleaned a second time and dropped).
        if (analyze(a) != std::vector<std::string>{a} || analyze(b) != std::vector<std::string>{b}) continue;
        queries.push_back({a, b});
    }

    // Correctness first: the three ways must find exactly the same papers.
    bool agree = true;
    for (const auto& q : queries) {
        const std::vector<std::uint32_t> viaIndex = indexAnd(index, q);
        std::vector<std::uint32_t> viaScan;
        for (std::size_t p = 0; p < papers.size(); ++p) {
            if (std::binary_search(words[p].begin(), words[p].end(), q[0]) &&
                std::binary_search(words[p].begin(), words[p].end(), q[1])) viaScan.push_back(static_cast<std::uint32_t>(p));
        }
        SearchOptions all;
        all.limit = 1;
        all.requireAllWords = true;
        agree = agree && viaIndex == viaScan && engine.search(q[0] + " " + q[1], all).totalMatches == viaIndex.size();
    }
    check(agree, "index, scan and the search engine must find the same papers for all 200 queries");

    const double indexTime = medianMicros(15, [&] {
        std::uint64_t total = 0;
        for (const auto& q : queries) total += indexAnd(index, q).size();
        g_sink += total;
    }) / queries.size();
    const double scanTime = medianMicros(5, [&] {
        std::uint64_t total = 0;
        for (const auto& q : queries) {
            for (std::size_t p = 0; p < papers.size(); ++p) {
                total += std::binary_search(words[p].begin(), words[p].end(), q[0]) &&
                         std::binary_search(words[p].begin(), words[p].end(), q[1]);
            }
        }
        g_sink += total;
    }) / queries.size();
    // The naive way: nothing prepared, read and clean the text of every paper for every query.
    const double naiveTime = medianMicros(3, [&] {
        std::uint64_t total = 0;
        for (std::size_t i = 0; i < 3; ++i) {
            const auto& q = queries[i];
            for (const Paper& paper : papers) {
                const std::vector<std::string> a = analyze(paper.title + " " + paper.abstractText);
                total += std::find(a.begin(), a.end(), q[0]) != a.end() && std::find(a.begin(), a.end(), q[1]) != a.end();
            }
        }
        g_sink += total;
    }) / 3.0;
    const double fullSearch = medianMicros(15, [&] {
        SearchOptions options;
        options.limit = 20;
        std::uint64_t total = 0;
        for (const auto& q : queries) total += engine.search(q[0] + " " + q[1], options).totalMatches;
        g_sink += total;
    }) / queries.size();

    say("  (average time for ONE query, over 200 queries; " + std::to_string(papers.size()) + " papers)");
    row("index: look up both words + join lists", fmtTime(indexTime), "the design we chose");
    row("scan, words prepared + sorted per paper", fmtTime(scanTime), fmtRatio(scanTime, indexTime) + " slower than the index");
    row("scan, nothing prepared (clean every text)", fmtTime(naiveTime), fmtRatio(naiveTime, indexTime) + " slower than the index");
    say();
    row("full search engine (BM25 + phrase + heap)", fmtTime(fullSearch), "includes ranking and per-field counts");
}

// ---------------------------------------------------------------------------------------------

void benchHashTable(const std::vector<Paper>& papers) {
    heading("3. Hash table: our own vs std::unordered_map");
    InvertedIndex index;
    index.build(papers);
    std::vector<std::string> keys;
    index.forEachTerm([&](const std::string& word, const std::vector<Posting>&) { keys.push_back(word); });
    std::sort(keys.begin(), keys.end());
    std::vector<std::string> missing;
    for (const std::string& key : keys) missing.push_back(key + "#");      // words that are not in the table

    say("  (" + std::to_string(keys.size()) + " different words as keys)");
    const double ourInsert = medianMicros(9, [&] {
        HashTable<std::size_t> table;
        for (std::size_t i = 0; i < keys.size(); ++i) table.insert(keys[i], i);
        g_sink += table.size();
    });
    const double stdInsert = medianMicros(9, [&] {
        std::unordered_map<std::string, std::size_t> table;
        for (std::size_t i = 0; i < keys.size(); ++i) table.emplace(keys[i], i);
        g_sink += table.size();
    });

    HashTable<std::size_t> ours;
    std::unordered_map<std::string, std::size_t> standard;
    for (std::size_t i = 0; i < keys.size(); ++i) {
        ours.insert(keys[i], i);
        standard.emplace(keys[i], i);
    }
    bool same = true;
    for (std::size_t i = 0; i < keys.size(); ++i) {
        const std::size_t* a = ours.find(keys[i]);
        same = same && a != nullptr && *a == i && standard.at(keys[i]) == i && ours.find(missing[i]) == nullptr;
    }
    check(same && ours.size() == standard.size(), "both tables must hold the same words and values");

    const double ourFind = medianMicros(15, [&] {
        std::uint64_t total = 0;
        for (const std::string& key : keys) total += ours.find(key) != nullptr;
        g_sink += total;
    });
    const double stdFind = medianMicros(15, [&] {
        std::uint64_t total = 0;
        for (const std::string& key : keys) total += standard.find(key) != standard.end();
        g_sink += total;
    });
    const double ourMiss = medianMicros(15, [&] {
        std::uint64_t total = 0;
        for (const std::string& key : missing) total += ours.find(key) != nullptr;
        g_sink += total;
    });
    const double stdMiss = medianMicros(15, [&] {
        std::uint64_t total = 0;
        for (const std::string& key : missing) total += standard.find(key) != standard.end();
        g_sink += total;
    });

    const double n = static_cast<double>(keys.size());
    std::ostringstream per;
    per << std::fixed << std::setprecision(0);
    row("insert all words: our table", fmtTime(ourInsert));
    row("insert all words: std::unordered_map", fmtTime(stdInsert), "ours is " + fmtRatio(ourInsert, stdInsert) + " the time of std");
    row("find every word: our table", fmtTime(ourFind), std::to_string(static_cast<int>(ourFind * 1000 / n)) + " ns per lookup");
    row("find every word: std::unordered_map", fmtTime(stdFind), std::to_string(static_cast<int>(stdFind * 1000 / n)) + " ns per lookup");
    row("look up missing words: our table", fmtTime(ourMiss), std::to_string(static_cast<int>(ourMiss * 1000 / n)) + " ns per lookup");
    row("look up missing words: std::unordered_map", fmtTime(stdMiss), std::to_string(static_cast<int>(stdMiss * 1000 / n)) + " ns per lookup");
    say("  our table: " + std::to_string(ours.bucketCount()) + " buckets for " + std::to_string(ours.size()) + " words");
}

// ---------------------------------------------------------------------------------------------

// The best k of n numbers, four ways.
void benchTopK(std::size_t n, std::size_t k, int repeats) {
    std::mt19937_64 random(7);
    std::vector<double> scores(n);
    for (double& s : scores) s = static_cast<double>(random() % 100000000) / 1000.0;

    auto viaOurHeap = [&] {
        auto worse = [](double a, double b) { return a < b; };
        MinHeap<double, decltype(worse)> heap(worse);
        for (const double s : scores) {
            if (heap.size() < k) heap.push(s);
            else if (worse(heap.top(), s)) heap.replaceTop(s);
        }
        std::vector<double> top;
        while (!heap.empty()) { top.push_back(heap.top()); heap.pop(); }
        std::reverse(top.begin(), top.end());
        return top;
    };
    auto viaStdHeap = [&] {
        std::priority_queue<double, std::vector<double>, std::greater<double>> heap;
        for (const double s : scores) {
            if (heap.size() < k) heap.push(s);
            else if (s > heap.top()) { heap.pop(); heap.push(s); }
        }
        std::vector<double> top;
        while (!heap.empty()) { top.push_back(heap.top()); heap.pop(); }
        std::reverse(top.begin(), top.end());
        return top;
    };
    auto viaPartialSort = [&] {
        std::vector<double> copy = scores;
        std::partial_sort(copy.begin(), copy.begin() + static_cast<std::ptrdiff_t>(k), copy.end(), std::greater<double>());
        copy.resize(k);
        return copy;
    };
    auto viaFullSort = [&] {
        std::vector<double> copy = scores;
        std::sort(copy.begin(), copy.end(), std::greater<double>());
        copy.resize(k);
        return copy;
    };

    const std::vector<double> expected = viaFullSort();
    check(viaOurHeap() == expected && viaStdHeap() == expected && viaPartialSort() == expected,
          "all four top-k methods must return the same " + std::to_string(k) + " numbers");

    const double a = medianMicros(repeats, [&] { g_sink += static_cast<std::uint64_t>(viaOurHeap()[0]); });
    const double b = medianMicros(repeats, [&] { g_sink += static_cast<std::uint64_t>(viaStdHeap()[0]); });
    const double c = medianMicros(repeats, [&] { g_sink += static_cast<std::uint64_t>(viaPartialSort()[0]); });
    const double d = medianMicros(repeats, [&] { g_sink += static_cast<std::uint64_t>(viaFullSort()[0]); });
    say("  best " + std::to_string(k) + " of " + std::to_string(n) + " numbers:");
    row("our min-heap (keeps only k)", fmtTime(a));
    row("std::priority_queue (keeps only k)", fmtTime(b));
    row("std::partial_sort", fmtTime(c));
    row("sort everything, take k (std::sort)", fmtTime(d), "our heap is " + fmtRatio(d, a) + " faster than this");
}

void benchHeap() {
    heading("4. Top results: our min-heap vs sorting everything");
    say("  (random scores; the search keeps only the best few, so a full sort wastes work)");
    benchTopK(7664, 20, 301);          // as many numbers as there are papers
    say();
    benchTopK(1000000, 20, 9);         // a collection 130 times bigger
}

// ---------------------------------------------------------------------------------------------

struct Entry {
    int key = 0;
    std::uint32_t position = 0;
};

void benchSort(const std::vector<Paper>& papers) {
    heading("5. Sorting: our merge sort vs std::stable_sort and std::sort");
    auto newerFirst = [](const Entry& a, const Entry& b) { return a.key > b.key; };

    auto run = [&](const std::string& label, const std::vector<Entry>& data, int repeats) {
        std::vector<Entry> a = data, b = data, c = data;
        mergeSort(a, newerFirst);
        std::stable_sort(b.begin(), b.end(), newerFirst);
        std::sort(c.begin(), c.end(), newerFirst);
        bool sameAsStable = true, sortedByStd = true;
        std::size_t differs = 0;
        for (std::size_t i = 0; i < data.size(); ++i) {
            sameAsStable = sameAsStable && a[i].position == b[i].position;
            if (c[i].position != b[i].position) ++differs;
        }
        for (std::size_t i = 1; i < data.size(); ++i) sortedByStd = sortedByStd && !(c[i - 1].key < c[i].key);
        check(sameAsStable, label + ": our merge sort must give exactly the order of std::stable_sort");
        check(sortedByStd, label + ": std::sort result must be sorted");

        const double ours = medianMicros(repeats, [&] { std::vector<Entry> x = data; mergeSort(x, newerFirst); g_sink += x[0].position; });
        const double stable = medianMicros(repeats, [&] { std::vector<Entry> x = data; std::stable_sort(x.begin(), x.end(), newerFirst); g_sink += x[0].position; });
        const double plain = medianMicros(repeats, [&] { std::vector<Entry> x = data; std::sort(x.begin(), x.end(), newerFirst); g_sink += x[0].position; });
        say("  " + label + ":");
        row("our merge sort (stable)", fmtTime(ours));
        row("std::stable_sort", fmtTime(stable), "ours is " + fmtRatio(ours, stable) + " the time of std");
        row("std::sort (NOT stable)", fmtTime(plain));
        say("    std::sort put " + std::to_string(differs) + " of " + std::to_string(data.size()) +
            " papers in a different place than a stable sort (they have the same year; their order was lost)");
    };

    std::vector<Entry> real;
    for (std::size_t p = 0; p < papers.size(); ++p) real.push_back({papers[p].year, static_cast<std::uint32_t>(p)});
    run("real data: all " + std::to_string(real.size()) + " papers by year, newest first", real, 201);

    std::mt19937 random(3);
    std::vector<Entry> big;
    for (std::uint32_t i = 0; i < 1000000; ++i) big.push_back({static_cast<int>(random() % 1000), i});
    say();
    run("1,000,000 entries with many equal keys", big, 5);
}

// ---------------------------------------------------------------------------------------------

void benchAvl(const std::vector<Paper>& papers) {
    heading("6. Year filter: our AVL tree vs the standard maps vs scanning everything");
    auto run = [&](const std::string& label, const std::vector<int>& years, int from, int to, int repeats) {
        AvlTree<int, std::uint32_t> avl;
        std::multimap<int, std::uint32_t> standard;               // one node per paper
        std::map<int, std::vector<std::uint32_t>> grouped;         // one node per year: the same idea as our tree
        const double buildAvl = medianMicros(3, [&] {
            AvlTree<int, std::uint32_t> t;
            for (std::size_t i = 0; i < years.size(); ++i) t.insert(years[i], static_cast<std::uint32_t>(i));
            g_sink += t.height();
        });
        for (std::size_t i = 0; i < years.size(); ++i) {
            avl.insert(years[i], static_cast<std::uint32_t>(i));
            standard.emplace(years[i], static_cast<std::uint32_t>(i));
            grouped[years[i]].push_back(static_cast<std::uint32_t>(i));
        }
        // The range is read through "volatile" so the compiler cannot work the answer out in advance
        // and skip the real work (it did exactly that in an earlier run: impossible 0.04 microseconds).
        volatile int rangeFrom = from;
        volatile int rangeTo = to;
        // All four ways do the SAME work: visit every paper in the range and add up its number. (An earlier version
        // let the standard map only add up the SIZE of each year's list, which is much less work and was unfair.)
        auto viaAvl = [&] {
            const int lo = rangeFrom;
            const int hi = rangeTo;
            std::uint64_t total = 0;
            avl.forEachInRange(lo, hi, [&](int, std::uint32_t paper) { total += paper; });
            return total;
        };
        auto viaMap = [&] {
            const int lo = rangeFrom;
            const int hi = rangeTo;
            std::uint64_t total = 0;
            for (auto it = standard.lower_bound(lo); it != standard.end() && it->first <= hi; ++it) total += it->second;
            return total;
        };
        auto viaGrouped = [&] {
            const int lo = rangeFrom;
            const int hi = rangeTo;
            std::uint64_t total = 0;
            for (auto it = grouped.lower_bound(lo); it != grouped.end() && it->first <= hi; ++it) {
                for (const std::uint32_t paper : it->second) total += paper;
            }
            return total;
        };
        auto viaScan = [&] {
            const int lo = rangeFrom;
            const int hi = rangeTo;
            std::uint64_t total = 0;
            for (std::size_t i = 0; i < years.size(); ++i) {
                if (years[i] >= lo && years[i] <= hi) total += i;
            }
            return total;
        };
        check(viaAvl() == viaMap() && viaMap() == viaScan() && viaScan() == viaGrouped(),
              label + ": all four must find exactly the same papers");
        std::uint64_t found = 0;
        for (const int year : years) found += (year >= from && year <= to);
        check(avl.isValid(), label + ": the AVL tree must stay balanced");

        const double a = medianMicros(repeats, [&] { g_sink += viaAvl(); });
        const double b = medianMicros(repeats, [&] { g_sink += viaMap(); });
        const double c = medianMicros(repeats, [&] { g_sink += viaScan(); });
        const double g = medianMicros(repeats, [&] { g_sink += viaGrouped(); });
        say("  " + label + " (range " + std::to_string(from) + " to " + std::to_string(to) + ", " +
            std::to_string(found) + " found, tree height " + std::to_string(avl.height()) + "):");
        row("our AVL tree", fmtTime(a));
        row("std::multimap (one node per paper)", fmtTime(b));
        row("std::map of lists (one node per year)", fmtTime(g), "the fair rival: same idea as our tree");
        row("scan every paper", fmtTime(c), fmtRatio(c, a) + " slower than the AVL tree");
        row("building the AVL tree", fmtTime(buildAvl));
    };

    std::vector<int> years;
    for (const Paper& paper : papers) years.push_back(paper.year);
    run("real data, " + std::to_string(years.size()) + " papers", years, 2020, 2024, 2001);

    std::mt19937 random(5);
    std::vector<int> many;
    for (int i = 0; i < 1000000; ++i) many.push_back(static_cast<int>(random() % 100000));
    say();
    run("synthetic, 1,000,000 papers, a narrow range", many, 50000, 50100, 301);
}

// ---------------------------------------------------------------------------------------------

void benchAutocomplete(const std::vector<Paper>& papers) {
    heading("7. Autocomplete: our trie vs scanning the whole word list");
    InvertedIndex index;
    index.build(papers);
    Suggester suggester(index);
    std::vector<std::pair<std::string, std::uint32_t>> vocabulary;
    index.forEachTerm([&](const std::string& word, const std::vector<Posting>& list) {
        vocabulary.emplace_back(word, static_cast<std::uint32_t>(list.size()));
    });
    std::sort(vocabulary.begin(), vocabulary.end());

    std::mt19937 random(9);
    std::vector<std::string> prefixes;
    while (prefixes.size() < 300) {
        const std::string& word = vocabulary[random() % vocabulary.size()].first;
        if (word.size() >= 3) prefixes.push_back(word.substr(0, 3));
    }
    auto viaScan = [&](const std::string& prefix) {
        std::vector<std::pair<std::uint32_t, std::string>> found;
        for (const auto& [word, count] : vocabulary) {
            if (word.compare(0, prefix.size(), prefix) == 0) found.emplace_back(count, word);
        }
        const std::size_t keep = std::min<std::size_t>(8, found.size());
        std::partial_sort(found.begin(), found.begin() + static_cast<std::ptrdiff_t>(keep), found.end(),
                          [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
        found.resize(keep);
        return found;
    };
    bool agree = true;
    for (const std::string& prefix : prefixes) {
        const std::vector<WordSuggestion> a = suggester.complete(prefix, 8);
        const auto b = viaScan(prefix);
        agree = agree && a.size() == b.size();
        for (std::size_t i = 0; agree && i < a.size(); ++i) agree = a[i].word == b[i].second && a[i].papers == b[i].first;
    }
    check(agree, "the trie and the scan must suggest the same 8 words for all 300 prefixes");

    const double trie = medianMicros(15, [&] {
        std::uint64_t total = 0;
        for (const std::string& prefix : prefixes) total += suggester.complete(prefix, 8).size();
        g_sink += total;
    }) / prefixes.size();
    const double scan = medianMicros(15, [&] {
        std::uint64_t total = 0;
        for (const std::string& prefix : prefixes) total += viaScan(prefix).size();
        g_sink += total;
    }) / prefixes.size();
    say("  (average time for ONE 3-letter prefix; " + std::to_string(vocabulary.size()) + " words)");
    row("trie", fmtTime(trie));
    row("scan the whole word list", fmtTime(scan), fmtRatio(scan, trie) + " the time of the trie");
}

// ---------------------------------------------------------------------------------------------

void benchGraphs(const std::vector<Paper>& papers) {
    heading("8. Graph algorithms on the real data");
    const CitationGraph graph(papers);
    const AuthorGraph authors(papers);

    std::size_t hub = 0;
    for (std::size_t p = 0; p < graph.paperCount(); ++p) {
        if (graph.citedBy(p).size() > graph.citedBy(hub).size()) hub = p;
    }
    say("  citation graph: " + std::to_string(graph.paperCount()) + " papers, " + std::to_string(graph.linkCount()) +
        " links. Busiest paper: cited by " + std::to_string(graph.citedBy(hub).size()) + " papers inside the collection.");
    std::size_t reached = 0;
    const double bfsTime = medianMicros(101, [&] { reached = graph.bfs(hub, Direction::Both, 2).size(); g_sink += reached; });
    row("BFS, 2 levels, both directions, from that paper", fmtTime(bfsTime), std::to_string(reached) + " papers reached");
    const double relatedTime = medianMicros(101, [&] { g_sink += graph.related(hub, 10).size(); });
    row("related papers (co-citation), that paper", fmtTime(relatedTime));
    PageRankResult rank;
    const double rankTime = medianMicros(9, [&] { rank = computePageRank(graph); g_sink += rank.rounds; });
    row("PageRank until it settles", fmtTime(rankTime), std::to_string(rank.rounds) + " rounds");
    std::vector<std::uint32_t> everything;
    for (std::size_t p = 0; p < papers.size(); ++p) everything.push_back(static_cast<std::uint32_t>(p));
    ReadingOrder order;
    const double orderTime = medianMicros(9, [&] { order = makeReadingOrder(graph, papers, everything); g_sink += order.steps.size(); });
    row("reading order of ALL papers", fmtTime(orderTime),
        std::to_string(order.loopCount) + " loops, " + std::to_string(order.papersInLoops) + " papers inside loops");
    check(order.steps.size() == papers.size(), "the reading order must contain every paper exactly once");

    std::mt19937 random(11);
    std::vector<std::pair<std::size_t, std::size_t>> pairs;
    for (int i = 0; i < 60; ++i) pairs.emplace_back(random() % authors.authorCount(), random() % authors.authorCount());
    std::size_t connected = 0, visited = 0;
    const double dijkstra = medianMicros(9, [&] {
        connected = 0;
        visited = 0;
        for (const auto& [from, to] : pairs) {
            const Chain chain = authors.shortestChain(from, to);
            connected += chain.found;
            visited += chain.pointsVisited;
        }
        g_sink += connected;
    }) / pairs.size();
    row("Dijkstra: cheapest chain between two authors", fmtTime(dijkstra),
        "average of 60 random pairs; " + std::to_string(connected) + " were connected");
    say("    (an unconnected pair makes Dijkstra explore the author's whole group before giving up)");
}

}  // namespace

int main(int argc, char** argv) {
    const std::string papersPath = argc > 1 ? argv[1] : std::string(DATA_DIR) + "/papers.tsv";
    const std::string resultsPath = argc > 2 ? argv[2] : "benchmark_results.txt";

    say("Cite2Read benchmarks");
#ifdef NDEBUG
    say("Build: RELEASE (optimised). These numbers are valid.");
#else
    say("WARNING: this is a DEBUG build. Numbers are far too slow and do not describe the design.");
    say("         Switch Visual Studio to x64-Release and run again before using any number.");
#endif
    LoadResult loaded;
    try {
        loaded = loadPapers(papersPath);
    } catch (const std::exception& error) {
        std::cerr << "Could not load " << papersPath << ": " << error.what() << "\n";
        return 1;
    }
    say("Data: " + papersPath);
    say(std::to_string(loaded.papers.size()) + " papers, each measurement repeated and the median reported.");

    benchStartup(loaded.papers);
    benchSearch(loaded.papers);
    benchHashTable(loaded.papers);
    benchHeap();
    benchSort(loaded.papers);
    benchAvl(loaded.papers);
    benchAutocomplete(loaded.papers);
    benchGraphs(loaded.papers);

    heading("Result");
    if (g_problems == 0) {
        say("  Every comparison gave the same answer on both sides: all checks passed.");
    } else {
        say("  " + std::to_string(g_problems) + " check(s) FAILED. Do not trust the numbers above until this is fixed.");
    }
    say("  (ignore this number: " + std::to_string(static_cast<unsigned long long>(g_sink)) + ")");

    std::ofstream file(resultsPath);
    if (file) {
        file << g_report.str();
        std::cout << "\nSaved to " << std::filesystem::absolute(resultsPath).string() << "\n";
    }
    return g_problems == 0 ? 0 : 2;
}
