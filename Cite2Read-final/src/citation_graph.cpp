// citation_graph.cpp

#include "citation_graph.h"

#include <algorithm>

#include "hash_table.h"
#include "min_heap.h"

CitationGraph::CitationGraph(const std::vector<Paper>& papers)
    : cites_(papers.size()), citedBy_(papers.size()) {
    // Refs are paper IDS ("W2163605009") but the graph uses POSITIONS (0, 1, 2, ...) because
    // positions index plain arrays, which is the fastest lookup there is.
    // Our own hash table turns each id into its position, once.
    HashTable<std::size_t> positionById;
    for (std::size_t i = 0; i < papers.size(); ++i) {
        positionById.insert(papers[i].id, i);
    }

    for (std::size_t from = 0; from < papers.size(); ++from) {
        std::vector<std::uint32_t>& list = cites_[from];
        for (const std::string& ref : papers[from].refs) {
            const std::size_t* to = positionById.find(ref);
            if (to == nullptr || *to == from) {
                ++skippedRefs_;               // not in our collection, or a paper citing itself
                continue;
            }
            list.push_back(static_cast<std::uint32_t>(*to));
        }
        // Sort, then drop repeats. Sorting makes the order predictable and makes repeats
        // sit next to each other, so one pass removes them.
        std::sort(list.begin(), list.end());
        const std::size_t before = list.size();
        list.erase(std::unique(list.begin(), list.end()), list.end());
        skippedRefs_ += before - list.size();
        linkCount_ += list.size();
    }

    // Now flip every arrow. We visit papers from smallest to largest position, so each
    // citedBy list is automatically filled in sorted order.
    for (std::size_t from = 0; from < cites_.size(); ++from) {
        for (const std::uint32_t to : cites_[from]) {
            citedBy_[to].push_back(static_cast<std::uint32_t>(from));
        }
    }
}

std::vector<Reached> CitationGraph::bfs(std::size_t start, Direction direction, int maxDepth) const {
    std::vector<Reached> found;
    if (start >= cites_.size() || maxDepth < 1) {
        return found;
    }

    // distance[p] = -1 means "not visited yet". This is the "visited" mark.
    std::vector<int> distance(cites_.size(), -1);
    distance[start] = 0;

    // The queue. `found` doubles as the queue: we add at the back, and `head` marks the next
    // paper to expand. Nothing is ever removed, so no shifting is needed.
    // (The start paper is not in `found`, so it is handled separately for the first round.)
    std::vector<std::uint32_t> queue;
    queue.push_back(static_cast<std::uint32_t>(start));

    const bool forward = direction == Direction::Cites || direction == Direction::Both;
    const bool backward = direction == Direction::CitedBy || direction == Direction::Both;

    for (std::size_t head = 0; head < queue.size(); ++head) {
        const std::uint32_t current = queue[head];
        if (distance[current] >= maxDepth) {
            continue;                         // the ripple stops here: do not expand further
        }
        auto visit = [&](std::uint32_t next) {
            if (distance[next] != -1) {
                return;                       // already reached by a shorter or equal way
            }
            distance[next] = distance[current] + 1;
            queue.push_back(next);
            found.push_back({next, distance[next]});
        };
        if (forward) {
            for (const std::uint32_t next : cites_[current]) visit(next);
        }
        if (backward) {
            for (const std::uint32_t next : citedBy_[current]) visit(next);
        }
    }
    return found;
}

std::vector<Related> CitationGraph::related(std::size_t paper, std::size_t limit) const {
    std::vector<Related> best;
    if (paper >= cites_.size() || limit == 0) {
        return best;
    }

    // shared[q] counts how many papers cite both `paper` and q.
    // `touched` remembers which entries we changed, so we only look at those afterwards.
    std::vector<std::uint32_t> shared(cites_.size(), 0);
    std::vector<std::uint32_t> touched;
    for (const std::uint32_t citer : citedBy_[paper]) {
        for (const std::uint32_t other : cites_[citer]) {
            if (other == paper) {
                continue;
            }
            if (shared[other] == 0) {
                touched.push_back(other);
            }
            ++shared[other];
        }
    }

    // Keep only the best `limit`, with our own heap (the same trick as in the search).
    // The heap's top is the WORST of the kept ones, so a better newcomer replaces it.
    auto isWorse = [](const Related& a, const Related& b) {
        return a.sharedCiters != b.sharedCiters ? a.sharedCiters < b.sharedCiters : a.paper > b.paper;
    };
    MinHeap<Related, decltype(isWorse)> heap(isWorse);
    for (const std::uint32_t candidate : touched) {
        const Related item{candidate, shared[candidate]};
        if (heap.size() < limit) {
            heap.push(item);
        } else if (isWorse(heap.top(), item)) {
            heap.replaceTop(item);
        }
    }

    best.resize(heap.size());
    for (std::size_t i = best.size(); i > 0; --i) {   // the heap gives worst first: fill from the back
        best[i - 1] = heap.top();
        heap.pop();
    }
    return best;
}
