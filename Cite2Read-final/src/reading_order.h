// reading_order.h
// A reading order for a group of papers: foundations first, newer work that builds on them later.
//
// THE IDEA: TOPOLOGICAL SORT
//   If paper A cites paper B, then B should be read BEFORE A (A builds on B).
//   A topological sort lists the papers so that every "must come first" rule is respected.
//
// KAHN'S METHOD
//   1. Count, for every paper, how many papers it still waits for (the papers it cites
//      that are not yet in the list).
//   2. Papers waiting for nobody are ready. They are ROUND 1 (stage 1: the foundation papers).
//      A min-heap hands them out oldest year first.
//   3. Each time a paper is added to the list, every paper that cites it waits for one paper less.
//      A paper that now waits for nobody becomes ready, but it goes into the NEXT round.
//   4. When a round is empty, the next round starts. Repeat until nothing is left.
//   So the list reads: all foundations, then everything that builds only on foundations, and so on.
//   The round number is the paper's STAGE: it is one more than the latest stage among the papers
//   it builds on.
//
// THE PROBLEM: LOOPS
//   Kahn's method only works when there are no loops. In a loop (A cites B, B cites C,
//   C cites A) every paper waits for another one, so none could ever start.
//   Loops exist in our data because about 2 percent of the links point to NEWER papers
//   (a paper cites something that appeared after it, for example an updated version).
//
// HOW WE HANDLE LOOPS: STRONGLY CONNECTED COMPONENTS (SCC)
//   An SCC is a group of papers where you can get from any paper to any other by following arrows.
//   Every loop lives inside one SCC. We find the SCCs with Tarjan's algorithm (one DFS), then
//   treat every SCC as ONE block. With each loop shrunk into a single block, the blocks cannot
//   form a loop any more (if they did, they would have been one bigger SCC), so Kahn's method works
//   on the blocks. Papers inside one block are listed together, oldest first, and are marked
//   as "in a loop" so the page can say so.
//
// SPEED (n = papers in the group, m = arrows between them)
//   Tarjan O(n + m), Kahn O(n + m + n log n) for the heaps.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "citation_graph.h"
#include "paper.h"

struct ReadingStep {
    std::uint32_t paper = 0;       // position in the papers vector
    int stage = 1;                 // 1 = foundation; larger = builds on more
    std::size_t loopSize = 1;      // 1 = normal; more than 1 = this paper is in a citation loop of this many papers
};

struct ReadingOrder {
    std::vector<ReadingStep> steps;     // read from the first to the last
    std::size_t linksUsed = 0;          // arrows between the chosen papers (the rules we had to respect)
    std::size_t loopCount = 0;          // number of loops (SCCs with more than one paper)
    std::size_t papersInLoops = 0;
};

// `chosen` are positions in `papers`. Repeats and positions that do not exist are ignored.
// Only arrows between chosen papers count.
ReadingOrder makeReadingOrder(const CitationGraph& graph, const std::vector<Paper>& papers,
                              const std::vector<std::uint32_t>& chosen);
