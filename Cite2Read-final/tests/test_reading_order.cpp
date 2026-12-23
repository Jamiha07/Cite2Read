// test_reading_order.cpp
// Tests for makeReadingOrder (Kahn's method + loop handling).

#include <algorithm>
#include <random>
#include <string>
#include <vector>

#include "loader.h"
#include "reading_order.h"
#include "test_support.h"

namespace {

Paper makePaper(const std::string& id, int year, std::vector<std::string> refs) {
    Paper paper;
    paper.id = id;
    paper.year = year;
    paper.refs = std::move(refs);
    return paper;
}

std::vector<std::uint32_t> all(std::size_t n) {
    std::vector<std::uint32_t> list;
    for (std::size_t i = 0; i < n; ++i) list.push_back(static_cast<std::uint32_t>(i));
    return list;
}

std::size_t positionInOrder(const ReadingOrder& order, std::uint32_t paper) {
    for (std::size_t i = 0; i < order.steps.size(); ++i) {
        if (order.steps[i].paper == paper) return i;
    }
    return order.steps.size();
}

// The rule that defines a correct answer: a cited paper (outside any loop) comes before its citer.
bool respectsEveryRule(const ReadingOrder& order, const CitationGraph& graph) {
    for (const ReadingStep& step : order.steps) {
        for (const std::uint32_t cited : graph.cites(step.paper)) {
            const std::size_t at = positionInOrder(order, cited);
            if (at == order.steps.size()) continue;                    // not in the chosen group
            const ReadingStep* other = &order.steps[at];
            const bool sameLoop = step.loopSize > 1 && other->loopSize > 1 && step.stage == other->stage;
            if (!sameLoop && at > positionInOrder(order, step.paper)) return false;
        }
    }
    return true;
}

void testChain() {
    // A (2022) cites B (2018) cites C (2015). Read C, then B, then A.
    const std::vector<Paper> papers = {makePaper("A", 2022, {"B"}), makePaper("B", 2018, {"C"}),
                                       makePaper("C", 2015, {})};
    const CitationGraph graph(papers);
    const ReadingOrder order = makeReadingOrder(graph, papers, all(3));
    CHECK(order.steps.size() == 3);
    CHECK(order.steps[0].paper == 2 && order.steps[0].stage == 1);
    CHECK(order.steps[1].paper == 1 && order.steps[1].stage == 2);
    CHECK(order.steps[2].paper == 0 && order.steps[2].stage == 3);
    CHECK(order.loopCount == 0 && order.papersInLoops == 0);
    CHECK(order.linksUsed == 2);
}

void testDiamondStages() {
    // D cites B and C; B and C both cite A.   A first, D last, B and C in between (older first).
    const std::vector<Paper> papers = {makePaper("A", 2010, {}), makePaper("B", 2014, {"A"}),
                                       makePaper("C", 2012, {"A"}), makePaper("D", 2020, {"B", "C"})};
    const CitationGraph graph(papers);
    const ReadingOrder order = makeReadingOrder(graph, papers, all(4));
    CHECK(order.steps.size() == 4);
    CHECK(order.steps[0].paper == 0);
    CHECK(order.steps[1].paper == 2);   // C (2012) before B (2014)
    CHECK(order.steps[2].paper == 1);
    CHECK(order.steps[3].paper == 3 && order.steps[3].stage == 3);
    CHECK(respectsEveryRule(order, graph));
}

void testUnrelatedPapersGoOldestFirst() {
    const std::vector<Paper> papers = {makePaper("A", 2021, {}), makePaper("B", 2011, {}), makePaper("C", 2016, {}),
                                       makePaper("D", 0, {})};   // unknown year goes last
    const CitationGraph graph(papers);
    const ReadingOrder order = makeReadingOrder(graph, papers, all(4));
    CHECK(order.steps.size() == 4);
    CHECK(order.steps[0].paper == 1 && order.steps[1].paper == 2 && order.steps[2].paper == 0 &&
          order.steps[3].paper == 3);
    for (const ReadingStep& step : order.steps) CHECK(step.stage == 1);
}

void testLoopDoesNotCrashAndIsReported() {
    // A cites B, B cites C, C cites A: a loop. E cites A (E must come after the whole loop).
    // F is a foundation that C cites too.
    const std::vector<Paper> papers = {makePaper("A", 2015, {"B"}),  makePaper("B", 2016, {"C"}),
                                       makePaper("C", 2014, {"A", "F"}), makePaper("E", 2020, {"A"}),
                                       makePaper("F", 2010, {})};
    const CitationGraph graph(papers);
    const ReadingOrder order = makeReadingOrder(graph, papers, all(5));
    CHECK(order.steps.size() == 5);                       // nothing is lost, nothing hangs
    CHECK(order.loopCount == 1 && order.papersInLoops == 3);
    CHECK(order.steps[0].paper == 4 && order.steps[0].loopSize == 1);    // F first
    for (std::size_t i = 1; i <= 3; ++i) CHECK(order.steps[i].loopSize == 3);
    CHECK(order.steps[1].paper == 2);                     // inside the loop, oldest first: C (2014)
    CHECK(order.steps[2].paper == 0);                     // A (2015)
    CHECK(order.steps[3].paper == 1);                     // B (2016)
    CHECK(order.steps[4].paper == 3 && order.steps[4].loopSize == 1);    // E last
    CHECK(order.steps[4].stage == 3);
}

void testTwoPaperLoopAndBigLoop() {
    const std::vector<Paper> two = {makePaper("A", 2010, {"B"}), makePaper("B", 2011, {"A"})};
    const CitationGraph graphTwo(two);
    const ReadingOrder orderTwo = makeReadingOrder(graphTwo, two, all(2));
    CHECK(orderTwo.steps.size() == 2 && orderTwo.loopCount == 1 && orderTwo.papersInLoops == 2);

    // One long ring of 5000 papers: also tests that nothing recurses deeply.
    std::vector<Paper> ring;
    for (int i = 0; i < 5000; ++i) {
        ring.push_back(makePaper("P" + std::to_string(i), 2000 + i % 20, {"P" + std::to_string((i + 1) % 5000)}));
    }
    const CitationGraph graphRing(ring);
    const ReadingOrder orderRing = makeReadingOrder(graphRing, ring, all(5000));
    CHECK(orderRing.steps.size() == 5000 && orderRing.loopCount == 1 && orderRing.papersInLoops == 5000);

    // One long chain of 20000 papers (a very deep DFS).
    std::vector<Paper> chain;
    for (int i = 0; i < 20000; ++i) {
        std::vector<std::string> refs;
        if (i + 1 < 20000) refs.push_back("P" + std::to_string(i + 1));
        chain.push_back(makePaper("P" + std::to_string(i), 2000, refs));
    }
    const CitationGraph graphChain(chain);
    const ReadingOrder orderChain = makeReadingOrder(graphChain, chain, all(20000));
    CHECK(orderChain.steps.size() == 20000 && orderChain.loopCount == 0);
    CHECK(orderChain.steps.front().paper == 19999 && orderChain.steps.back().paper == 0);
    CHECK(orderChain.steps.back().stage == 20000);
}

void testOnlyChosenPapersAndBadInput() {
    // B is in the middle of A -> B -> C, but only A and C are chosen: no rule between them.
    const std::vector<Paper> papers = {makePaper("A", 2020, {"B"}), makePaper("B", 2018, {"C"}),
                                       makePaper("C", 2015, {})};
    const CitationGraph graph(papers);
    const ReadingOrder order = makeReadingOrder(graph, papers, {0, 2, 2, 99});   // repeat and bad position
    CHECK(order.steps.size() == 2);
    CHECK(order.linksUsed == 0);
    CHECK(order.steps[0].paper == 2 && order.steps[1].paper == 0);   // only by year
    CHECK(makeReadingOrder(graph, papers, {}).steps.empty());
}

// Random graphs with loops: the order must always contain every paper once and respect every rule.
void testRandomGraphs() {
    std::mt19937 random(11);
    for (int round = 0; round < 30; ++round) {
        const std::size_t n = 5 + random() % 60;
        std::vector<Paper> papers;
        for (std::size_t i = 0; i < n; ++i) {
            std::vector<std::string> refs;
            const std::size_t count = random() % 4;
            for (std::size_t k = 0; k < count; ++k) refs.push_back("P" + std::to_string(random() % n));
            papers.push_back(makePaper("P" + std::to_string(i), 2000 + static_cast<int>(random() % 25), refs));
        }
        const CitationGraph graph(papers);
        const ReadingOrder order = makeReadingOrder(graph, papers, all(n));
        CHECK(order.steps.size() == n);
        std::vector<int> seen(n, 0);
        for (const ReadingStep& step : order.steps) ++seen[step.paper];
        CHECK(std::all_of(seen.begin(), seen.end(), [](int c) { return c == 1; }));
        CHECK(respectsEveryRule(order, graph));
        for (std::size_t i = 1; i < order.steps.size(); ++i) {      // foundations first: stages never go down
            CHECK(order.steps[i].stage >= order.steps[i - 1].stage);
        }
    }
}

void testRealData() {
    LoadResult loaded;
    try {
        loaded = loadPapers(std::string(DATA_DIR) + "/papers.tsv");
    } catch (const std::exception&) {
        return;
    }
    if (loaded.papers.empty()) return;
    const CitationGraph graph(loaded.papers);
    const ReadingOrder order = makeReadingOrder(graph, loaded.papers, all(loaded.papers.size()));
    CHECK(order.steps.size() == loaded.papers.size());   // all 7,664 papers, loops included
    CHECK(order.linksUsed == graph.linkCount());
}

}  // namespace

int main() {
    testChain();
    testDiamondStages();
    testUnrelatedPapersGoOldestFirst();
    testLoopDoesNotCrashAndIsReported();
    testTwoPaperLoopAndBigLoop();
    testOnlyChosenPapersAndBadInput();
    testRandomGraphs();
    testRealData();
    return finishTests();
}
