// test_pagerank.cpp
// Tests for computePageRank.

#include <cmath>
#include <string>
#include <vector>

#include "pagerank.h"
#include "test_support.h"

namespace {

Paper makePaper(const std::string& id, std::vector<std::string> refs) {
    Paper paper;
    paper.id = id;
    paper.refs = std::move(refs);
    return paper;
}

double total(const std::vector<double>& scores) {
    double sum = 0.0;
    for (const double s : scores) sum += s;
    return sum;
}

void testEmpty() {
    const std::vector<Paper> papers;
    const CitationGraph graph(papers);
    const PageRankResult result = computePageRank(graph);
    CHECK(result.score.empty());
    CHECK(result.converged);
}

void testScoresAddUpToOneAndConverge() {
    const std::vector<Paper> papers = {makePaper("A", {"B", "C"}), makePaper("B", {"C"}), makePaper("C", {}),
                                       makePaper("D", {"C"}),      makePaper("E", {})};
    const CitationGraph graph(papers);
    const PageRankResult result = computePageRank(graph);
    CHECK(result.converged);
    CHECK(result.rounds < 100);
    CHECK(std::fabs(total(result.score) - 1.0) < 1e-9);
    for (const double s : result.score) CHECK(s > 0.0);
}

void testCitedPaperWins() {
    // C is cited by A, B and D. It must have the top score. A is cited by nobody.
    const std::vector<Paper> papers = {makePaper("A", {"B", "C"}), makePaper("B", {"C"}), makePaper("C", {}),
                                       makePaper("D", {"C"})};
    const CitationGraph graph(papers);
    const PageRankResult result = computePageRank(graph);
    for (std::size_t p = 0; p < 4; ++p) {
        if (p != 2) CHECK(result.score[2] > result.score[p]);
    }
    CHECK(result.score[0] <= result.score[1]);   // B is cited by A, A is cited by nobody
}

// The key idea: ONE citation from an important paper beats SEVERAL from unimportant ones.
void testQualityBeatsQuantity() {
    // Hub is cited by 4 papers. Big is cited by 1 paper, but that paper is Hub.
    // Small is cited by 2 nobodies. Importance flows Hub -> Big.
    std::vector<Paper> papers = {makePaper("Hub", {"Big"}), makePaper("Big", {}),   makePaper("Small", {}),
                                 makePaper("x1", {"Hub"}),  makePaper("x2", {"Hub"}), makePaper("x3", {"Hub"}),
                                 makePaper("x4", {"Hub"}),  makePaper("y1", {"Small"}), makePaper("y2", {"Small"})};
    const CitationGraph graph(papers);
    const PageRankResult result = computePageRank(graph);
    CHECK(result.score[1] > result.score[2]);   // Big (1 citer, but Hub) beats Small (2 citers)
}

// Every paper in a loop is equal, and a loop does not break anything.
void testLoopGivesEqualScores() {
    const std::vector<Paper> papers = {makePaper("A", {"B"}), makePaper("B", {"C"}), makePaper("C", {"A"})};
    const CitationGraph graph(papers);
    const PageRankResult result = computePageRank(graph);
    CHECK(result.converged);
    CHECK(std::fabs(result.score[0] - result.score[1]) < 1e-9);
    CHECK(std::fabs(result.score[1] - result.score[2]) < 1e-9);
    CHECK(std::fabs(total(result.score) - 1.0) < 1e-9);
}

void testNoLinksAtAllMeansEqualScores() {
    const std::vector<Paper> papers = {makePaper("A", {}), makePaper("B", {}), makePaper("C", {}), makePaper("D", {})};
    const CitationGraph graph(papers);
    const PageRankResult result = computePageRank(graph);
    for (const double s : result.score) CHECK(std::fabs(s - 0.25) < 1e-9);
}

// A fake record cannot win: only the real arrows count, never the citedBy number.
void testBogusCitedByNumberIsIgnored() {
    std::vector<Paper> papers = {makePaper("Real", {}), makePaper("Fake", {}), makePaper("a", {"Real"}),
                                 makePaper("b", {"Real"})};
    papers[1].citedBy = 169635;
    const CitationGraph graph(papers);
    const PageRankResult result = computePageRank(graph);
    CHECK(result.score[0] > result.score[1]);
}

void testMaxRoundsIsRespected() {
    const std::vector<Paper> papers = {makePaper("A", {"B"}), makePaper("B", {"C"}), makePaper("C", {})};
    const CitationGraph graph(papers);
    const PageRankResult result = computePageRank(graph, 0.85, 1e-300, 3);
    CHECK(result.rounds == 3);
    CHECK(!result.converged);
    CHECK(std::fabs(total(result.score) - 1.0) < 1e-9);
}

}  // namespace

int main() {
    testEmpty();
    testScoresAddUpToOneAndConverge();
    testCitedPaperWins();
    testQualityBeatsQuantity();
    testLoopGivesEqualScores();
    testNoLinksAtAllMeansEqualScores();
    testBogusCitedByNumberIsIgnored();
    testMaxRoundsIsRespected();
    return finishTests();
}
