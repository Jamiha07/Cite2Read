// author_graph.cpp

#include "author_graph.h"

#include <algorithm>
#include <iterator>
#include <limits>

#include "merge_sort.h"
#include "min_heap.h"

namespace {

// Splits a name into lowercase words. Letters, digits and non-English (UTF-8) bytes make a word.
std::vector<std::string> nameWords(const std::string& text) {
    std::vector<std::string> words;
    std::string current;
    for (const unsigned char c : text) {
        const bool isWordByte = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c >= 0x80;
        if (isWordByte) {
            current.push_back(static_cast<char>((c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c));
        } else if (!current.empty()) {
            words.push_back(std::move(current));
            current.clear();
        }
    }
    if (!current.empty()) {
        words.push_back(std::move(current));
    }
    return words;
}

// A point waiting in Dijkstra's heap: "we can reach `point` with total cost `cost`".
struct Waiting {
    long cost = 0;
    std::uint32_t point = 0;
};

bool costsMore(const Waiting& a, const Waiting& b) {   // heap order: the cheaper entry is "smaller"
    return a.cost != b.cost ? a.cost < b.cost : a.point < b.point;
}

constexpr std::uint32_t kNobody = std::numeric_limits<std::uint32_t>::max();
constexpr std::size_t kPrefixWordsKept = 200;   // for an unfinished last word, how many name words to try

}  // namespace

AuthorGraph::AuthorGraph(const std::vector<Paper>& papers) : authorsOfPaper_(papers.size()) {
    for (std::size_t p = 0; p < papers.size(); ++p) {
        std::vector<std::uint32_t>& list = authorsOfPaper_[p];
        for (const Author& author : papers[p].authors) {
            if (author.id.empty()) {
                continue;
            }
            std::size_t index;
            if (const std::size_t* known = authorIndexById_.find(author.id)) {
                index = *known;
            } else {
                index = authors_.size();
                authors_.push_back({author.id, author.name, 0});
                papersOfAuthor_.emplace_back();
                authorIndexById_.insert(author.id, index);
            }
            list.push_back(static_cast<std::uint32_t>(index));
        }
        std::sort(list.begin(), list.end());
        list.erase(std::unique(list.begin(), list.end()), list.end());
        for (const std::uint32_t a : list) {
            papersOfAuthor_[a].push_back(static_cast<std::uint32_t>(p));   // papers come in order: lists stay sorted
            ++authors_[a].paperCount;
        }
    }

    // The name index. Authors are added in order, so every list is sorted without extra work.
    for (std::size_t a = 0; a < authors_.size(); ++a) {
        std::vector<std::string> words = nameWords(authors_[a].name);
        std::sort(words.begin(), words.end());
        words.erase(std::unique(words.begin(), words.end()), words.end());
        for (const std::string& word : words) {
            authorsByNameWord_.findOrInsert(word).push_back(static_cast<std::uint32_t>(a));
        }
    }
    authorsByNameWord_.forEach([&](const std::string& word, const std::vector<std::uint32_t>& list) {
        nameWords_.insert(word, static_cast<std::uint32_t>(list.size()));
    });
}

std::vector<std::uint32_t> AuthorGraph::search(const std::string& query, std::size_t limit) const {
    std::vector<std::string> words = nameWords(query);
    std::vector<std::uint32_t> candidates;
    if (words.empty() || limit == 0) {
        return candidates;
    }
    const bool endsWithSpace = !query.empty() && (query.back() == ' ');   // "ana " = finished word

    for (std::size_t w = 0; w < words.size(); ++w) {
        std::vector<std::uint32_t> matching;
        const bool unfinished = (w + 1 == words.size()) && !endsWithSpace;
        if (unfinished) {
            // The last word may be half typed: use the trie to find the name words that start with it.
            for (const Completion& completion : nameWords_.complete(words[w], kPrefixWordsKept)) {
                const std::vector<std::uint32_t>* list = authorsByNameWord_.find(completion.word);
                matching.insert(matching.end(), list->begin(), list->end());
            }
            std::sort(matching.begin(), matching.end());
            matching.erase(std::unique(matching.begin(), matching.end()), matching.end());
        } else if (const std::vector<std::uint32_t>* list = authorsByNameWord_.find(words[w])) {
            matching = *list;
        }
        if (w == 0) {
            candidates = std::move(matching);
        } else {
            std::vector<std::uint32_t> both;
            std::set_intersection(candidates.begin(), candidates.end(), matching.begin(), matching.end(),
                                  std::back_inserter(both));
            candidates = std::move(both);
        }
        if (candidates.empty()) {
            break;
        }
    }

    // Most prolific first (stable: ties keep their order, which is the order of first appearance).
    mergeSort(candidates, [this](std::uint32_t a, std::uint32_t b) {
        return authors_[a].paperCount > authors_[b].paperCount;
    });
    if (candidates.size() > limit) {
        candidates.resize(limit);
    }
    return candidates;
}

Chain AuthorGraph::shortestChain(std::size_t from, std::size_t to) const {
    Chain chain;
    if (from >= authors_.size() || to >= authors_.size()) {
        return chain;
    }
    // Points are numbered: papers 0 .. P-1, then authors P .. P+A-1.
    const std::uint32_t paperTotal = static_cast<std::uint32_t>(authorsOfPaper_.size());
    const std::size_t pointTotal = authorsOfPaper_.size() + authors_.size();
    const std::uint32_t start = paperTotal + static_cast<std::uint32_t>(from);
    const std::uint32_t goal = paperTotal + static_cast<std::uint32_t>(to);

    const long infinity = std::numeric_limits<long>::max();
    std::vector<long> cost(pointTotal, infinity);       // cheapest cost found so far
    std::vector<std::uint32_t> cameFrom(pointTotal, kNobody);
    std::vector<bool> finished(pointTotal, false);

    MinHeap<Waiting, bool (*)(const Waiting&, const Waiting&)> heap(costsMore);
    cost[start] = 0;
    heap.push({0, start});

    while (!heap.empty()) {
        const Waiting now = heap.top();
        heap.pop();
        if (finished[now.point]) {
            continue;                                   // an out-of-date entry: a cheaper one came first
        }
        finished[now.point] = true;
        ++chain.pointsVisited;
        if (now.point == goal) {
            break;                                      // the goal's cost is final: we are done
        }

        auto relax = [&](std::uint32_t next, long lineCostHere) {
            const long through = now.cost + lineCostHere;
            if (!finished[next] && through < cost[next]) {
                cost[next] = through;
                cameFrom[next] = now.point;
                heap.push({through, next});
            }
        };
        if (now.point >= paperTotal) {                  // an author: lines go to the papers they wrote
            for (const std::uint32_t paper : papersOfAuthor_[now.point - paperTotal]) {
                relax(paper, lineCost(authorsOfPaper_[paper].size()));
            }
        } else {                                        // a paper: lines go to its authors
            const std::vector<std::uint32_t>& authors = authorsOfPaper_[now.point];
            const long line = lineCost(authors.size());
            for (const std::uint32_t author : authors) {
                relax(paperTotal + author, line);
            }
        }
    }

    if (cost[goal] == infinity) {
        return chain;                                   // not connected
    }
    chain.found = true;
    chain.cost = cost[goal];
    for (std::uint32_t point = goal; point != kNobody; point = cameFrom[point]) {
        chain.steps.push_back(point >= paperTotal ? ChainStep{false, point - paperTotal} : ChainStep{true, point});
    }
    std::reverse(chain.steps.begin(), chain.steps.end());   // we walked from the goal back to the start
    return chain;
}
