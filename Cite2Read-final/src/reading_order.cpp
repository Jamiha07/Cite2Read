// reading_order.cpp

#include "reading_order.h"

#include <algorithm>
#include <utility>
#include <limits>

#include "min_heap.h"

namespace {

// A block waiting in the "ready" heap. The heap hands out its SMALLEST item first, so "smaller"
// here means "should be read earlier": the older year, and for the same year the smaller position.
struct ReadyBlock {
    int year = 0;
    std::uint32_t firstPaper = 0;
    std::uint32_t block = 0;
};

bool readsEarlier(const ReadyBlock& a, const ReadyBlock& b) {
    return a.year != b.year ? a.year < b.year : a.firstPaper < b.firstPaper;
}

}  // namespace

ReadingOrder makeReadingOrder(const CitationGraph& graph, const std::vector<Paper>& papers,
                              const std::vector<std::uint32_t>& chosen) {
    ReadingOrder order;

    // ---- Step 1: the group as its own small graph ----
    // local[p] = number of paper p inside the group, or -1 if p is not in the group.
    std::vector<int> local(graph.paperCount(), -1);
    std::vector<std::uint32_t> member;                 // member[i] = position of group paper i
    for (const std::uint32_t paper : chosen) {
        if (paper < graph.paperCount() && local[paper] == -1) {
            local[paper] = static_cast<int>(member.size());
            member.push_back(paper);
        }
    }
    const std::size_t m = member.size();
    std::vector<std::vector<std::uint32_t>> cites(m);   // only arrows from group paper to group paper
    for (std::size_t i = 0; i < m; ++i) {
        for (const std::uint32_t other : graph.cites(member[i])) {
            if (local[other] != -1) {
                cites[i].push_back(static_cast<std::uint32_t>(local[other]));
                ++order.linksUsed;
            }
        }
    }

    // ---- Step 2: find the loops (Tarjan's strongly connected components) ----
    // Done with our own stack of "where was I" notes instead of recursion, so a long chain of
    // citations cannot overflow the program's call stack.
    std::vector<int> visitNumber(m, -1);   // when the DFS first reached the paper (-1 = not yet)
    std::vector<int> lowest(m, 0);         // the smallest visit number reachable from this paper's subtree
    std::vector<bool> onStack(m, false);
    std::vector<int> block(m, -1);         // which block (SCC) each paper ends up in
    std::vector<std::uint32_t> openPapers; // papers reached but not yet put in a block
    struct Frame {
        std::uint32_t paper;
        std::size_t nextArrow;
    };
    std::vector<Frame> walk;
    int counter = 0;
    int blockCount = 0;

    for (std::size_t root = 0; root < m; ++root) {
        if (visitNumber[root] != -1) {
            continue;
        }
        visitNumber[root] = lowest[root] = counter++;
        openPapers.push_back(static_cast<std::uint32_t>(root));
        onStack[root] = true;
        walk.push_back({static_cast<std::uint32_t>(root), 0});

        while (!walk.empty()) {
            const std::uint32_t v = walk.back().paper;
            if (walk.back().nextArrow < cites[v].size()) {
                const std::uint32_t w = cites[v][walk.back().nextArrow++];
                if (visitNumber[w] == -1) {                 // new paper: go deeper
                    visitNumber[w] = lowest[w] = counter++;
                    openPapers.push_back(w);
                    onStack[w] = true;
                    walk.push_back({w, 0});
                } else if (onStack[w]) {                    // an arrow back into the current path: a loop
                    lowest[v] = std::min(lowest[v], visitNumber[w]);
                }
                continue;
            }
            // All arrows of v are done. If v is the "head" of its group, everything above it
            // on openPapers is one loop (or a single paper): close it as a block.
            if (lowest[v] == visitNumber[v]) {
                std::uint32_t top;
                do {
                    top = openPapers.back();
                    openPapers.pop_back();
                    onStack[top] = false;
                    block[top] = blockCount;
                } while (top != v);
                ++blockCount;
            }
            walk.pop_back();
            if (!walk.empty()) {
                const std::uint32_t parent = walk.back().paper;
                lowest[parent] = std::min(lowest[parent], lowest[v]);
            }
        }
    }

    // ---- Step 3: the blocks, and the rules between them ----
    const std::size_t blocks = static_cast<std::size_t>(blockCount);
    std::vector<std::vector<std::uint32_t>> blockMembers(blocks);
    for (std::size_t i = 0; i < m; ++i) {
        blockMembers[block[i]].push_back(static_cast<std::uint32_t>(i));
    }
    auto yearOf = [&](std::uint32_t localPaper) {
        const int year = papers[member[localPaper]].year;
        return year > 0 ? year : std::numeric_limits<int>::max();   // unknown year: read it last
    };
    for (std::vector<std::uint32_t>& group : blockMembers) {
        std::sort(group.begin(), group.end(), [&](std::uint32_t a, std::uint32_t b) {
            return yearOf(a) != yearOf(b) ? yearOf(a) < yearOf(b) : member[a] < member[b];
        });
    }

    // waitingFor[b] = how many arrows leave block b toward other blocks (b cites them: read them first)
    // readers[b]    = the blocks that cite b (they wait for b)
    std::vector<std::size_t> waitingFor(blocks, 0);
    std::vector<std::vector<std::uint32_t>> readers(blocks);
    for (std::size_t i = 0; i < m; ++i) {
        for (const std::uint32_t j : cites[i]) {
            if (block[i] != block[j]) {
                ++waitingFor[block[i]];
                readers[block[j]].push_back(static_cast<std::uint32_t>(block[i]));
            }
        }
    }

    // ---- Step 4: Kahn's method on the blocks, one ROUND (stage) at a time ----
    // Round 1: every block that waits for nobody, oldest first. Finishing them frees some other
    // blocks; those go into round 2, and so on. So the list reads "all foundations, then everything
    // that builds only on foundations, then the next level ...", and every paper's stage is its round.
    using ReadyHeap = MinHeap<ReadyBlock, bool (*)(const ReadyBlock&, const ReadyBlock&)>;
    std::vector<int> stage(blocks, 1);
    ReadyHeap thisRound(readsEarlier);
    ReadyHeap nextRound(readsEarlier);
    auto makeReady = [&](ReadyHeap& heap, std::size_t b) {
        const std::uint32_t first = blockMembers[b].front();
        heap.push({yearOf(first), member[first], static_cast<std::uint32_t>(b)});
    };
    for (std::size_t b = 0; b < blocks; ++b) {
        if (waitingFor[b] == 0) {
            makeReady(thisRound, b);
        }
    }

    order.steps.reserve(m);
    int round = 1;
    while (!thisRound.empty()) {
        while (!thisRound.empty()) {
            const std::size_t b = thisRound.top().block;
            thisRound.pop();
            stage[b] = round;
            const std::vector<std::uint32_t>& group = blockMembers[b];
            if (group.size() > 1) {
                ++order.loopCount;
                order.papersInLoops += group.size();
            }
            for (const std::uint32_t i : group) {
                order.steps.push_back({member[i], round, group.size()});
            }
            for (const std::uint32_t reader : readers[b]) {
                if (--waitingFor[reader] == 0) {
                    makeReady(nextRound, reader);   // its last prerequisite is in this round: it reads next round
                }
            }
        }
        std::swap(thisRound, nextRound);
        ++round;
    }
    return order;   // order.steps.size() == m: with loops shrunk into blocks, nothing can get stuck
}
