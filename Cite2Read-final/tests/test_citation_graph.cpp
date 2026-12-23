// test_citation_graph.cpp
// Tests for CitationGraph: building the arrows, BFS, and related papers.

#include <algorithm>
#include <string>
#include <vector>

#include "citation_graph.h"
#include "loader.h"
#include "test_support.h"

namespace {

Paper makePaper(const std::string& id, std::vector<std::string> refs) {
    Paper paper;
    paper.id = id;
    paper.refs = std::move(refs);
    return paper;
}

using List = std::vector<std::uint32_t>;

// Small world (positions in brackets):
//   [0] A cites B, C         [1] B cites D        [2] C cites D, B
//   [3] D cites nothing      [4] E cites D, C     [5] F cites nobody and nobody cites F
std::vector<Paper> smallWorld() {
    return {makePaper("A", {"B", "C"}), makePaper("B", {"D"}),     makePaper("C", {"D", "B"}),
            makePaper("D", {}),         makePaper("E", {"D", "C"}), makePaper("F", {})};
}

void testArrowsGoBothWays() {
    const std::vector<Paper> papers = smallWorld();
    const CitationGraph graph(papers);
    CHECK(graph.paperCount() == 6);
    CHECK(graph.linkCount() == 7);
    CHECK(graph.skippedRefs() == 0);
    CHECK(graph.cites(0) == (List{1, 2}));
    CHECK(graph.cites(2) == (List{1, 3}));          // sorted, even though the file said D, B
    CHECK(graph.cites(3).empty());
    CHECK(graph.citedBy(3) == (List{1, 2, 4}));     // D is cited by B, C and E
    CHECK(graph.citedBy(1) == (List{0, 2}));
    CHECK(graph.citedBy(0).empty());
    CHECK(graph.cites(5).empty() && graph.citedBy(5).empty());   // an isolated paper
}

void testBadRefsAreSkippedAndCounted() {
    std::vector<Paper> papers = {makePaper("A", {"B", "B", "A", "GHOST"}), makePaper("B", {})};
    const CitationGraph graph(papers);
    CHECK(graph.linkCount() == 1);                  // only A -> B
    CHECK(graph.skippedRefs() == 3);                // the second B, the self-citation, GHOST
    CHECK(graph.cites(0) == (List{1}));
    CHECK(graph.citedBy(1) == (List{0}));
}

void testEmptyGraph() {
    const std::vector<Paper> papers;
    const CitationGraph graph(papers);
    CHECK(graph.paperCount() == 0);
    CHECK(graph.linkCount() == 0);
    CHECK(graph.bfs(0, Direction::Both, 3).empty());
    CHECK(graph.related(0, 5).empty());
}

void testBfsLevels() {
    const std::vector<Paper> papers = smallWorld();
    const CitationGraph graph(papers);

    // From A following "cites": B and C at distance 1, then D at distance 2.
    const std::vector<Reached> forward = graph.bfs(0, Direction::Cites, 5);
    CHECK(forward.size() == 3);
    CHECK(forward[0].paper == 1 && forward[0].distance == 1);
    CHECK(forward[1].paper == 2 && forward[1].distance == 1);
    CHECK(forward[2].paper == 3 && forward[2].distance == 2);

    // D is reachable from A in two ways (A-B-D and A-C-D) but must appear only once.
    CHECK(std::count_if(forward.begin(), forward.end(), [](const Reached& r) { return r.paper == 3; }) == 1);

    // Depth limit: only distance 1.
    const std::vector<Reached> shallow = graph.bfs(0, Direction::Cites, 1);
    CHECK(shallow.size() == 2);

    // Backward from D: B, C, E cite it (distance 1), then A cites B and C (distance 2).
    const std::vector<Reached> backward = graph.bfs(3, Direction::CitedBy, 5);
    CHECK(backward.size() == 4);
    CHECK(backward[3].paper == 0 && backward[3].distance == 2);

    // Both directions from B reach everything except the isolated F.
    CHECK(graph.bfs(1, Direction::Both, 10).size() == 4);
}

void testBfsNeverReturnsStartAndHandlesBadInput() {
    const std::vector<Paper> papers = smallWorld();
    const CitationGraph graph(papers);
    for (const Reached& r : graph.bfs(2, Direction::Both, 10)) {
        CHECK(r.paper != 2);
    }
    CHECK(graph.bfs(5, Direction::Both, 10).empty());      // isolated paper
    CHECK(graph.bfs(0, Direction::Both, 0).empty());       // depth 0
    CHECK(graph.bfs(99, Direction::Both, 3).empty());      // no such paper
}

void testBfsSurvivesLoops() {
    // A cites B, B cites C, C cites A: a loop. BFS must stop, not run forever.
    std::vector<Paper> papers = {makePaper("A", {"B"}), makePaper("B", {"C"}), makePaper("C", {"A"})};
    const CitationGraph graph(papers);
    const std::vector<Reached> found = graph.bfs(0, Direction::Cites, 100);
    CHECK(found.size() == 2);
    CHECK(found[1].paper == 2 && found[1].distance == 2);
}

void testRelatedByCoCitation() {
    const std::vector<Paper> papers = smallWorld();
    const CitationGraph graph(papers);

    // Papers citing B (position 1): A and C.   A also cites C, C also cites D.
    // So C was cited together with B once (by A), and D once (by C).
    const std::vector<Related> related = graph.related(1, 10);
    CHECK(related.size() == 2);
    CHECK(related[0].paper == 2 && related[0].sharedCiters == 1);   // tie: smaller position first
    CHECK(related[1].paper == 3 && related[1].sharedCiters == 1);

    // D (position 3) is cited by B, C, E.  C is cited together with D by E (E cites D and C)
    // and B is cited together with D by C (C cites D and B).  Nothing else.
    const std::vector<Related> forD = graph.related(3, 10);
    CHECK(forD.size() == 2);
}

void testRelatedCountsAndLimit() {
    // X and Y are both cited by P1, P2, P3. Z is cited together with X only by P1.
    std::vector<Paper> papers = {makePaper("X", {}), makePaper("Y", {}), makePaper("Z", {}),
                                 makePaper("P1", {"X", "Y", "Z"}), makePaper("P2", {"X", "Y"}),
                                 makePaper("P3", {"X", "Y"})};
    const CitationGraph graph(papers);
    const std::vector<Related> related = graph.related(0, 10);
    CHECK(related.size() == 2);
    CHECK(related[0].paper == 1 && related[0].sharedCiters == 3);   // Y: cited together 3 times
    CHECK(related[1].paper == 2 && related[1].sharedCiters == 1);   // Z: once
    const std::vector<Related> top1 = graph.related(0, 1);
    CHECK(top1.size() == 1 && top1[0].paper == 1);
    CHECK(graph.related(0, 0).empty());
    CHECK(graph.related(5, 10).empty());                            // P3 is cited by nobody
}

void testRealDataSanity() {
    // Runs on the real collection if it can be found. Skips quietly otherwise.
    const std::string path = std::string(DATA_DIR) + "/papers.tsv";
    LoadResult loaded;
    try {
        loaded = loadPapers(path);
    } catch (const std::exception&) {
        return;
    }
    if (loaded.papers.empty()) {
        return;
    }
    const CitationGraph graph(loaded.papers);
    std::size_t outTotal = 0;
    std::size_t inTotal = 0;
    for (std::size_t p = 0; p < graph.paperCount(); ++p) {
        outTotal += graph.cites(p).size();
        inTotal += graph.citedBy(p).size();
        CHECK(std::is_sorted(graph.cites(p).begin(), graph.cites(p).end()));
        CHECK(std::is_sorted(graph.citedBy(p).begin(), graph.citedBy(p).end()));
    }
    CHECK(outTotal == graph.linkCount());   // every arrow was stored once in each direction
    CHECK(inTotal == graph.linkCount());
}

}  // namespace

int main() {
    testArrowsGoBothWays();
    testBadRefsAreSkippedAndCounted();
    testEmptyGraph();
    testBfsLevels();
    testBfsNeverReturnsStartAndHandlesBadInput();
    testBfsSurvivesLoops();
    testRelatedByCoCitation();
    testRelatedCountsAndLimit();
    testRealDataSanity();
    return finishTests();
}
