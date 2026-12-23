// test_search_engine.cpp
// Tests for SearchEngine, on a few small papers where we know the right answer by hand.

#include <algorithm>
#include <cstddef>
#include <random>
#include <string>
#include <vector>

#include "inverted_index.h"
#include "search_engine.h"
#include "test_support.h"

namespace {

Paper makePaper(const std::string& title, const std::string& abstractText, int year, int citedBy,
                std::vector<std::string> domains) {
    Paper paper;
    paper.title = title;
    paper.abstractText = abstractText;
    paper.year = year;
    paper.citedBy = citedBy;
    paper.domains = std::move(domains);
    return paper;
}

//  0: satellite in the title and twice in the abstract      (a real satellite paper)
//  1: satellite once, deep inside a long health abstract    (only a passing mention)
//  2: deep learning + tumor, all in the title
//  3: satellite in the title, remote sensing paper
//  4: unrelated
std::vector<Paper> samplePapers() {
    return {
        makePaper("Satellite image classification",
                  "We classify satellite images using deep learning on satellite data", 2018, 10, {"rs"}),
        makePaper("Global burden of disease",
                  "We use satellite data once to estimate exposure to disease risks across many countries "
                  "and compare health outcomes disease rates risks factors populations and regions over time",
                  2020, 100, {"medbio"}),
        makePaper("Deep learning for tumor detection", "Deep learning finds tumor regions in scans", 2022, 50,
                  {"cs", "medbio"}),
        makePaper("Remote sensing with satellite", "Remote sensing and satellite imagery with deep learning", 2016, 5,
                  {"rs", "cs"}),
        makePaper("Graph algorithms", "Shortest path methods for graphs", 2010, 1, {"cs"}),
    };
}

struct Fixture {
    std::vector<Paper> papers = samplePapers();
    InvertedIndex index;
    Fixture() { index.build(papers); }
};

bool contains(const std::vector<std::string>& list, const std::string& value) {
    return std::find(list.begin(), list.end(), value) != list.end();
}

std::vector<std::uint32_t> papersOf(const SearchResult& result) {
    std::vector<std::uint32_t> ids;
    for (const SearchHit& hit : result.hits) {
        ids.push_back(hit.paper);
    }
    return ids;
}

void testRealMatchesBeatPassingMentions() {
    Fixture f;
    SearchEngine engine(f.papers, f.index);
    const SearchResult result = engine.search("satellite");
    CHECK(result.totalMatches == 3);
    CHECK(result.hits.size() == 3);
    if (result.hits.size() != 3) {
        return;
    }
    CHECK(result.hits[2].paper == 1);                          // the passing mention comes last
    CHECK(result.hits[0].paper == 0 || result.hits[0].paper == 3);
    CHECK(result.hits[0].score >= result.hits[1].score && result.hits[1].score >= result.hits[2].score);
}

void testMoreMatchedWordsRankHigher() {
    Fixture f;
    SearchEngine engine(f.papers, f.index);
    const SearchResult result = engine.search("deep learning tumor");
    CHECK(!result.hits.empty() && result.hits[0].paper == 2);   // has all three words, in the title
    if (!result.hits.empty()) {
        CHECK(result.hits[0].matchedTerms.size() == 3);
        CHECK(result.hits[0].titleTerms.size() == 3);
    }
}

void testExplanationLists() {
    Fixture f;
    SearchEngine engine(f.papers, f.index);
    const SearchResult result = engine.search("satellite tumor");
    for (const SearchHit& hit : result.hits) {
        if (hit.paper == 1) {                                  // satellite only, and only in the abstract
            CHECK(hit.matchedTerms == (std::vector<std::string>{"satellite"}));
            CHECK(hit.titleTerms.empty());
        }
        if (hit.paper == 3) {                                  // satellite in the title
            CHECK(contains(hit.titleTerms, "satellite"));
            CHECK(!contains(hit.matchedTerms, "tumor"));
        }
    }
}

void testRequireAllWords() {
    Fixture f;
    SearchEngine engine(f.papers, f.index);
    SearchOptions all;
    all.requireAllWords = true;
    CHECK(engine.search("satellite tumor", all).totalMatches == 0);        // no paper has both
    CHECK(engine.search("satellite tumor").totalMatches == 4);             // any word: papers 0, 1, 2, 3
    const SearchResult both = engine.search("deep learning", all);
    CHECK(both.totalMatches == 3);                                         // papers 0, 2, 3
    std::vector<std::uint32_t> ids = papersOf(both);
    std::sort(ids.begin(), ids.end());
    CHECK(ids == (std::vector<std::uint32_t>{0, 2, 3}));
}

void testDomainFilterAndCounts() {
    Fixture f;
    SearchEngine engine(f.papers, f.index);
    SearchOptions onlyRs;
    onlyRs.domain = "rs";
    const SearchResult result = engine.search("satellite", onlyRs);
    CHECK(result.totalMatches == 2);
    CHECK(result.matchesInAllDomains == 3);                  // the filter hides paper 1, the count does not
    std::vector<std::uint32_t> ids = papersOf(result);
    std::sort(ids.begin(), ids.end());
    CHECK(ids == (std::vector<std::uint32_t>{0, 3}));

    // The counts ignore the filter: they describe all papers that match the words.
    // satellite: paper 0 {rs}, paper 1 {medbio}, paper 3 {rs, cs}  ->  rs 2, cs 1, medbio 1
    const std::vector<std::pair<std::string, std::size_t>> expected{{"rs", 2}, {"cs", 1}, {"medbio", 1}};
    CHECK(result.domainCounts == expected);

    SearchOptions nobody;
    nobody.domain = "no-such-domain";
    CHECK(engine.search("satellite", nobody).totalMatches == 0);
}

void testLimit() {
    Fixture f;
    SearchEngine engine(f.papers, f.index);
    SearchOptions one;
    one.limit = 1;
    const SearchResult top = engine.search("satellite", one);
    const SearchResult everything = engine.search("satellite");
    CHECK(top.hits.size() == 1);
    CHECK(top.totalMatches == 3);                                          // still counts all matches
    CHECK(!everything.hits.empty() && top.hits[0].paper == everything.hits[0].paper);

    SearchOptions zero;
    zero.limit = 0;
    const SearchResult none = engine.search("satellite", zero);
    CHECK(none.hits.empty() && none.totalMatches == 3);
}

void testSortByYearAndCitations() {
    Fixture f;
    SearchEngine engine(f.papers, f.index);

    SearchOptions newest;
    newest.sortBy = SortBy::NewestFirst;
    const SearchResult byYear = engine.search("satellite", newest);
    CHECK(papersOf(byYear) == (std::vector<std::uint32_t>{1, 0, 3}));      // 2020, 2018, 2016

    SearchOptions cited;
    cited.sortBy = SortBy::MostCited;
    const SearchResult byCites = engine.search("satellite", cited);
    CHECK(papersOf(byCites) == (std::vector<std::uint32_t>{1, 0, 3}));     // 100, 10, 5
}

void testNothingToSearch() {
    Fixture f;
    SearchEngine engine(f.papers, f.index);
    CHECK(engine.search("").hits.empty());
    CHECK(engine.search("the of and").hits.empty());       // only stop words
    CHECK(engine.search("!!!").totalMatches == 0);
    CHECK(engine.search("xylophone").totalMatches == 0);
    CHECK(engine.search("xylophone").domainCounts.empty());
}

void testRepeatedAndPluralWords() {
    Fixture f;
    SearchEngine engine(f.papers, f.index);
    const SearchResult plain = engine.search("satellite");
    const SearchResult messy = engine.search("Satellites SATELLITE satellite");
    CHECK(messy.queryTerms == (std::vector<std::string>{"satellite"}));
    CHECK(papersOf(plain) == papersOf(messy));
    CHECK(!plain.hits.empty() && plain.hits[0].score == messy.hits[0].score);
}

void testEqualPapersKeepFileOrder() {
    std::vector<Paper> papers{
        makePaper("Alpha title", "alpha abstract text here", 2020, 1, {}),
        makePaper("Alpha title", "alpha abstract text here", 2020, 1, {}),
        makePaper("Alpha title", "alpha abstract text here", 2020, 1, {}),
    };
    InvertedIndex index;
    index.build(papers);
    SearchEngine engine(papers, index);
    CHECK(papersOf(engine.search("alpha")) == (std::vector<std::uint32_t>{0, 1, 2}));
}

void testEmptyCollection() {
    std::vector<Paper> papers;
    InvertedIndex index;
    index.build(papers);
    SearchEngine engine(papers, index);
    const SearchResult result = engine.search("anything");
    CHECK(result.hits.empty() && result.totalMatches == 0);
}

// The heap must give exactly the same best papers as "score everything and sort".
// We check it with many random papers: the top 5 must be the first 5 of the top 100,
// and scores must never go up as we go down the list.
void testTopKAgreesWithBiggerLists() {
    const std::vector<std::string> vocabulary{"graph", "image", "tumor", "satellite", "model", "cell",
                                              "network", "data", "deep", "cancer", "forest", "road"};
    std::mt19937 random(31337);
    std::vector<Paper> papers;
    for (int i = 0; i < 400; ++i) {
        std::string title;
        std::string abstractText;
        for (int w = 0; w < 3; ++w) {
            title += vocabulary[random() % vocabulary.size()] + " ";
        }
        for (int w = 0; w < 30; ++w) {
            abstractText += vocabulary[random() % vocabulary.size()] + " ";
        }
        papers.push_back(makePaper(title, abstractText, 2000 + static_cast<int>(random() % 25), 1, {}));
    }
    InvertedIndex index;
    index.build(papers);
    SearchEngine engine(papers, index);

    for (const std::string query : {"tumor", "graph network", "deep image satellite", "data"}) {
        SearchOptions small;
        small.limit = 5;
        SearchOptions big;
        big.limit = 100;
        const SearchResult a = engine.search(query, small);
        const SearchResult b = engine.search(query, big);
        CHECK(a.hits.size() == 5);
        bool samePrefix = a.hits.size() <= b.hits.size();
        for (std::size_t i = 0; samePrefix && i < a.hits.size(); ++i) {
            samePrefix = a.hits[i].paper == b.hits[i].paper;
        }
        CHECK(samePrefix);
        bool sorted = true;
        for (std::size_t i = 1; i < b.hits.size(); ++i) {
            sorted = sorted && b.hits[i - 1].score >= b.hits[i].score;
        }
        CHECK(sorted);
    }
}

// ---------------- phrase bonus ----------------

void testPhraseBonus() {
    // Both papers contain "satellite" and "imagery" once in the abstract and have the same length.
    // Only the first has them side by side, in the typed order.
    std::vector<Paper> papers = {
        makePaper("Study one", "we use imagery from a weather satellite today", 2020, 1, {"rs"}),
        makePaper("Study two", "we use satellite imagery from a weather map today", 2020, 1, {"rs"}),
        makePaper("Satellite imagery", "we use weather maps today in a study", 2020, 1, {"rs"}),
        makePaper("Study four", "satellite only here and nothing else in this study", 2020, 1, {"rs"}),
    };
    InvertedIndex index;
    index.build(papers);
    const SearchEngine engine(papers, index);
    SearchOptions options;
    options.limit = 10;
    const SearchResult result = engine.search("satellite imagery", options);
    CHECK(result.hits.size() == 4);
    CHECK(result.totalMatches == 4);                       // the bonus never changes WHICH papers match
    std::vector<std::uint32_t> order;
    bool phraseOfFirst = false, phraseOfSecond = false, phraseOfThird = false, phraseOfFourth = true;
    for (const SearchHit& hit : result.hits) {
        order.push_back(hit.paper);
        if (hit.paper == 0) phraseOfFirst = hit.phrase;
        if (hit.paper == 1) phraseOfSecond = hit.phrase;
        if (hit.paper == 2) phraseOfThird = hit.phrase;
        if (hit.paper == 3) phraseOfFourth = hit.phrase;
    }
    CHECK(!phraseOfFirst);                                 // both words, but not side by side
    CHECK(phraseOfSecond);                                 // the phrase, in the abstract
    CHECK(phraseOfThird);                                  // the phrase, in the title
    CHECK(!phraseOfFourth);                                // only one of the words
    auto rank = [&](std::uint32_t paper) { return std::find(order.begin(), order.end(), paper) - order.begin(); };
    CHECK(rank(2) < rank(1));                              // a title phrase beats an abstract phrase
    CHECK(rank(1) < rank(0));                              // a phrase beats the same words apart
    CHECK(rank(0) < rank(3));                              // both words still beat one word
}

void testPhraseOrderAndSingleWords() {
    std::vector<Paper> papers = {
        makePaper("a", "imagery satellite are words here", 2020, 1, {}),   // reversed order: no phrase
        makePaper("b", "satellite imagery are words here", 2020, 1, {}),
    };
    InvertedIndex index;
    index.build(papers);
    const SearchEngine engine(papers, index);
    SearchOptions options;
    options.limit = 5;
    const SearchResult result = engine.search("satellite imagery", options);
    CHECK(result.hits.size() == 2);
    CHECK(result.hits[0].paper == 1 && result.hits[0].phrase);
    CHECK(result.hits[1].paper == 0 && !result.hits[1].phrase);
    // one word: there is no phrase
    for (const SearchHit& hit : engine.search("satellite", options).hits) CHECK(!hit.phrase);
    // the limit is respected even though the engine looks at more papers inside
    options.limit = 1;
    CHECK(engine.search("satellite imagery", options).hits.size() == 1);
    options.limit = 0;
    CHECK(engine.search("satellite imagery", options).hits.empty());
}

// With many matches the phrase paper can start outside the top `limit` by words alone and still climb in.
void testPhraseClimbsIntoTheTop() {
    std::vector<Paper> papers;
    for (int i = 0; i < 60; ++i) {
        // 60 papers with both words far apart, repeated: they score high on words alone
        papers.push_back(makePaper("t", "satellite satellite satellite images imagery imagery imagery weather", 2020, 1, {}));
    }
    papers.push_back(makePaper("t", "satellite imagery weather weather weather weather weather weather weather", 2020, 1, {}));
    InvertedIndex index;
    index.build(papers);
    const SearchEngine engine(papers, index);
    SearchOptions options;
    options.limit = 5;
    const SearchResult result = engine.search("satellite imagery", options);
    CHECK(result.hits.size() == 5);
    CHECK(result.totalMatches == 61);
}

}  // namespace

int main() {
    testPhraseBonus();
    testPhraseOrderAndSingleWords();
    testPhraseClimbsIntoTheTop();
    testRealMatchesBeatPassingMentions();
    testMoreMatchedWordsRankHigher();
    testExplanationLists();
    testRequireAllWords();
    testDomainFilterAndCounts();
    testLimit();
    testSortByYearAndCitations();
    testNothingToSearch();
    testRepeatedAndPluralWords();
    testEqualPapersKeepFileOrder();
    testEmptyCollection();
    testTopKAgreesWithBiggerLists();
    return finishTests();
}
