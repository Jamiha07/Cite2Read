// citation_graph.h
// The citation graph: which paper cites which.
//
// THE IDEA
//   Every paper is a POINT (a "node"). Every citation is an ARROW (an "edge"):
//   "A cites B" is an arrow from A to B. A graph is just points plus arrows.
//
// HOW WE STORE IT: ADJACENCY LISTS
//   For every paper we keep two lists of paper positions:
//     cites(p)    : the papers that p cites          (arrows leaving p)
//     citedBy(p)  : the papers that cite p           (arrows arriving at p)
//   The data file only tells us "A cites B". We store the arrow in BOTH directions so that
//   both questions are fast: "what does A build on?" and "who builds on B?". Without
//   citedBy we would have to scan every paper to answer the second question.
//
//   Why not an adjacency MATRIX (a table with one row and one column per paper)?
//   7,664 x 7,664 = 58 million cells, but there are only about 30,000 arrows.
//   The matrix would be 99.95 percent empty. Lists only store the arrows that exist.
//
// BFS (breadth-first search)
//   Start at one paper and visit its neighbours first (distance 1), then THEIR neighbours
//   (distance 2), and so on, level by level, like ripples in water. Because it goes level by
//   level, the first time BFS reaches a paper it has found the SHORTEST way there.
//   It uses a queue (first in, first out) and a "visited" mark so no paper is visited twice.
//
// RELATED PAPERS BY CO-CITATION
//   Two papers are "co-cited" when a third paper cites both of them. If many different papers
//   cite both X and Y, then X and Y are probably about the same thing. So the papers related
//   to P are the ones that are most often cited TOGETHER with P:
//     for every paper C that cites P:  for every other paper Q that C cites:  score(Q) += 1
//
// SPEED (n = papers, m = arrows)
//   build            : O(n + m)
//   cites / citedBy  : O(1) (the list already exists)
//   bfs              : O(n + m) in the worst case, only the reached part is touched
//   related          : O(total number of papers cited by the citers of P), then O(k log k)
//   memory           : O(n + m)

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "paper.h"

// A paper found by BFS, and how many arrows away it is from the start.
struct Reached {
    std::uint32_t paper = 0;   // position in the papers vector
    int distance = 0;          // 1 = direct neighbour, 2 = neighbour of a neighbour, ...
};

// A paper related to the one we asked about.
struct Related {
    std::uint32_t paper = 0;          // position in the papers vector
    std::uint32_t sharedCiters = 0;   // how many papers cite both it and the one we asked about
};

// Which way BFS may walk along the arrows.
enum class Direction {
    Cites,     // follow arrows forward: toward older work this paper builds on
    CitedBy,   // follow arrows backward: toward newer work that builds on this paper
    Both,      // either way: "any paper connected to this one"
};

class CitationGraph {
public:
    // Builds the graph from the `refs` of every paper. Papers are identified by their
    // position in `papers`. The vector is not kept: after this, the graph stands on its own.
    // Arrows that cannot be used are skipped and counted (see skippedRefs): a ref to a paper
    // that is not in the collection, a paper citing itself, or the same ref listed twice.
    explicit CitationGraph(const std::vector<Paper>& papers);

    std::size_t paperCount() const { return cites_.size(); }
    std::size_t linkCount() const { return linkCount_; }
    std::size_t skippedRefs() const { return skippedRefs_; }

    // Positions must be smaller than paperCount(). Both lists are sorted, smallest first.
    const std::vector<std::uint32_t>& cites(std::size_t paper) const { return cites_[paper]; }
    const std::vector<std::uint32_t>& citedBy(std::size_t paper) const { return citedBy_[paper]; }

    // Every paper within `maxDepth` arrows of `start` (not including `start` itself),
    // nearest first. Papers at the same distance come in the order they were found.
    std::vector<Reached> bfs(std::size_t start, Direction direction, int maxDepth) const;

    // The `limit` papers most often cited together with `paper`, best first.
    // Ties are broken by the smaller position, so the answer is always the same.
    std::vector<Related> related(std::size_t paper, std::size_t limit) const;

private:
    std::vector<std::vector<std::uint32_t>> cites_;     // cites_[a] = papers that a cites
    std::vector<std::vector<std::uint32_t>> citedBy_;   // citedBy_[b] = papers that cite b
    std::size_t linkCount_ = 0;
    std::size_t skippedRefs_ = 0;
};
