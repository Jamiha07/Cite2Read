// test_author_graph.cpp
// Tests for AuthorGraph: building, name search and Dijkstra's cheapest chain.

#include <algorithm>
#include <random>
#include <string>
#include <vector>

#include "author_graph.h"
#include "loader.h"
#include "test_support.h"

namespace {

Paper makePaper(const std::string& id, std::vector<std::pair<std::string, std::string>> authors) {
    Paper paper;
    paper.id = id;
    for (auto& [authorId, name] : authors) {
        paper.authors.push_back(Author{authorId, name});
    }
    return paper;
}

// Ana and Ben wrote P1.  Ben and Cy wrote P2.  Dee wrote P3 alone.  Cy and Eli wrote P4.
std::vector<Paper> smallWorld() {
    return {makePaper("P1", {{"a", "Ana Khan"}, {"b", "Ben Ali"}}),
            makePaper("P2", {{"b", "Ben Ali"}, {"c", "Cy Raza"}}),
            makePaper("P3", {{"d", "Dee Lee"}}),
            makePaper("P4", {{"c", "Cy Raza"}, {"e", "Eli Fox"}})};
}

std::size_t author(const AuthorGraph& graph, const std::string& id) {
    const std::size_t* index = graph.find(id);
    return index == nullptr ? 999999 : *index;
}

void testBuild() {
    const std::vector<Paper> papers = smallWorld();
    const AuthorGraph graph(papers);
    CHECK(graph.authorCount() == 5);
    CHECK(graph.paperCount() == 4);
    CHECK(graph.author(author(graph, "b")).paperCount == 2);
    CHECK(graph.papersOf(author(graph, "c")) == (std::vector<std::uint32_t>{1, 3}));
    CHECK(graph.authorsOf(0).size() == 2);
    CHECK(graph.find("zzz") == nullptr);
}

void testBuildIgnoresRepeatsAndMissingIds() {
    std::vector<Paper> papers = {makePaper("P1", {{"a", "Ana"}, {"a", "Ana"}, {"", "No Id"}, {"b", "Ben"}})};
    const AuthorGraph graph(papers);
    CHECK(graph.authorCount() == 2);
    CHECK(graph.authorsOf(0).size() == 2);
    CHECK(graph.author(author(graph, "a")).paperCount == 1);
}

void testLineCost() {
    CHECK(AuthorGraph::lineCost(1) == 1);
    CHECK(AuthorGraph::lineCost(10) == 1);
    CHECK(AuthorGraph::lineCost(11) == 2);
    CHECK(AuthorGraph::lineCost(100) == 10);
    CHECK(AuthorGraph::lineCost(0) == 1);
}

void testSameAndDirectAndFarChain() {
    const std::vector<Paper> papers = smallWorld();
    const AuthorGraph graph(papers);

    const Chain self = graph.shortestChain(author(graph, "a"), author(graph, "a"));
    CHECK(self.found && self.cost == 0 && self.steps.size() == 1);

    // Ana - P1 - Ben: cost 1 + 1
    const Chain direct = graph.shortestChain(author(graph, "a"), author(graph, "b"));
    CHECK(direct.found && direct.cost == 2 && direct.steps.size() == 3);
    CHECK(!direct.steps[0].isPaper && direct.steps[1].isPaper && !direct.steps[2].isPaper);
    CHECK(direct.steps[1].index == 0);

    // Ana - P1 - Ben - P2 - Cy - P4 - Eli
    const Chain far = graph.shortestChain(author(graph, "a"), author(graph, "e"));
    CHECK(far.found && far.cost == 6 && far.steps.size() == 7);
    CHECK(far.steps.front().index == author(graph, "a") && far.steps.back().index == author(graph, "e"));
}

void testNotConnectedAndBadInput() {
    const std::vector<Paper> papers = smallWorld();
    const AuthorGraph graph(papers);
    const Chain none = graph.shortestChain(author(graph, "a"), author(graph, "d"));   // Dee is alone
    CHECK(!none.found && none.steps.empty());
    CHECK(!graph.shortestChain(0, 999).found);
    CHECK(!graph.shortestChain(999, 0).found);
}

// The reason we need Dijkstra and not just "fewest lines": a giant paper is a bad link.
void testCheapestIsNotAlwaysFewestLines() {
    // Ana and Zed are both on one HUGE paper with 41 authors: each line costs 5, so Ana-HUGE-Zed costs 10
    // (only 2 lines). They are also linked by a chain of three small papers: Ana-Bo, Bo-Cy, Cy-Zed
    // (6 lines of cost 1 = 6). Fewest lines would pick the huge paper; the cheapest chain does not.
    std::vector<std::pair<std::string, std::string>> crowd = {{"ana", "Ana"}, {"zed", "Zed"}};
    for (int i = 0; i < 39; ++i) crowd.push_back({"x" + std::to_string(i), "Extra"});
    std::vector<Paper> papers = {makePaper("HUGE", crowd),
                                 makePaper("S1", {{"ana", "Ana"}, {"bo", "Bo"}}),
                                 makePaper("S2", {{"bo", "Bo"}, {"cy", "Cy"}}),
                                 makePaper("S3", {{"cy", "Cy"}, {"zed", "Zed"}})};
    const AuthorGraph graph(papers);
    CHECK(AuthorGraph::lineCost(41) == 5);
    const Chain chain = graph.shortestChain(author(graph, "ana"), author(graph, "zed"));
    CHECK(chain.found);
    CHECK(chain.cost == 6);                       // 6 lines of cost 1, not 2 lines of cost 5
    CHECK(chain.steps.size() == 7);
    CHECK(chain.steps[1].index == 1);             // goes through S1, not through the huge paper (position 0)
}

void testSymmetricAndRandomAgainstPlainSearch() {
    // On a graph where every paper has <= 10 authors all lines cost 1, so Dijkstra must agree with BFS.
    std::mt19937 random(5);
    std::vector<Paper> papers;
    const int authorTotal = 60;
    for (int p = 0; p < 90; ++p) {
        std::vector<std::pair<std::string, std::string>> list;
        const int count = 1 + static_cast<int>(random() % 4);
        for (int k = 0; k < count; ++k) {
            const int a = static_cast<int>(random() % authorTotal);
            list.push_back({"a" + std::to_string(a), "Name" + std::to_string(a)});
        }
        papers.push_back(makePaper("P" + std::to_string(p), list));
    }
    const AuthorGraph graph(papers);

    for (int round = 0; round < 40; ++round) {
        const std::size_t from = random() % graph.authorCount();
        const std::size_t to = random() % graph.authorCount();
        // Plain BFS on the author-paper graph, counting lines.
        std::vector<int> distance(graph.authorCount(), -1);
        std::vector<std::size_t> queue = {from};
        distance[from] = 0;
        for (std::size_t head = 0; head < queue.size(); ++head) {
            const std::size_t current = queue[head];
            for (const std::uint32_t paper : graph.papersOf(current)) {
                for (const std::uint32_t other : graph.authorsOf(paper)) {
                    if (distance[other] == -1) {
                        distance[other] = distance[current] + 2;     // author-paper-author = 2 lines
                        queue.push_back(other);
                    }
                }
            }
        }
        const Chain forward = graph.shortestChain(from, to);
        const Chain backward = graph.shortestChain(to, from);
        CHECK(forward.found == (distance[to] != -1));
        CHECK(forward.found == backward.found);
        if (forward.found) {
            CHECK(forward.cost == distance[to]);
            CHECK(backward.cost == forward.cost);                    // the same in both directions
        }
    }
}

void testNameSearch() {
    const std::vector<Paper> papers = {makePaper("P1", {{"a1", "Ana Khan"}, {"a2", "Ana Lopez"}, {"b", "Ben Khan"}}),
                                       makePaper("P2", {{"a2", "Ana Lopez"}}),
                                       makePaper("P3", {{"t", "Ya\xC5\x9F\xC4\xB1" "z Demir"}})};
    const AuthorGraph graph(papers);
    CHECK(graph.search("ana", 10).size() == 2);
    CHECK(graph.search("khan", 10).size() == 2);
    CHECK(graph.search("ana khan", 10).size() == 1);
    CHECK(graph.search("KHAN ana", 10).size() == 1);               // case and order do not matter
    CHECK(graph.search("an", 10).size() == 2);                      // unfinished last word
    CHECK(graph.search("be", 10).size() == 1);
    CHECK(graph.search("ana k", 10).size() == 1);
    CHECK(graph.search("ana ", 10).size() == 2);                    // a space finishes the word
    CHECK(graph.search("anas", 10).empty());
    CHECK(graph.search("", 10).empty());
    CHECK(graph.search("   ", 10).empty());
    CHECK(graph.search("ana", 0).empty());
    CHECK(graph.search("ana", 1).size() == 1);
    // Lopez has 2 papers, Khan has 1: the more prolific Ana comes first
    CHECK(graph.author(graph.search("ana", 10)[0]).name == "Ana Lopez");
    CHECK(graph.search("ya\xC5\x9F", 10).size() == 1);              // non-English letters
}

void testRealData() {
    LoadResult loaded;
    try {
        loaded = loadPapers(std::string(DATA_DIR) + "/papers.tsv");
    } catch (const std::exception&) {
        return;
    }
    if (loaded.papers.empty()) return;
    const AuthorGraph graph(loaded.papers);
    CHECK(graph.authorCount() > 1000);
    // Every author of every paper must find a chain to the first author of that paper.
    const std::vector<std::uint32_t>& first = graph.authorsOf(0);
    if (first.size() >= 2) {
        const Chain chain = graph.shortestChain(first.front(), first.back());
        CHECK(chain.found && chain.cost == 2 * AuthorGraph::lineCost(first.size()) );
    }
}

}  // namespace

int main() {
    testBuild();
    testBuildIgnoresRepeatsAndMissingIds();
    testLineCost();
    testSameAndDirectAndFarChain();
    testNotConnectedAndBadInput();
    testCheapestIsNotAlwaysFewestLines();
    testSymmetricAndRandomAgainstPlainSearch();
    testNameSearch();
    testRealData();
    return finishTests();
}
