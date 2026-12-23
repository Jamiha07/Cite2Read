// test_narrow_by_topics.cpp
// Tests for suggestNarrowWords (narrow by) and buildTopics (topic browser).

#include <algorithm>
#include <string>
#include <vector>

#include "inverted_index.h"
#include "loader.h"
#include "narrow_by.h"
#include "test_support.h"
#include "topics.h"

namespace {

Paper makePaper(const std::string& title, const std::string& abstractText, std::vector<std::string> domains = {}) {
    Paper paper;
    paper.title = title;
    paper.abstractText = abstractText;
    paper.domains = std::move(domains);
    return paper;
}

bool has(const std::vector<NarrowWord>& words, const std::string& word) {
    return std::any_of(words.begin(), words.end(), [&](const NarrowWord& w) { return w.word == word; });
}

// 30 papers about "tumor": 12 brain, 9 lung, 5 breast, 4 nothing special. All of them say "patients".
// 170 other papers about satellites: they also say "patients" now and then, and a few say "brain".
struct Fixture {
    std::vector<Paper> papers;
    std::vector<std::uint32_t> tumorPapers;
    InvertedIndex index;
    Fixture() {
        auto addTumor = [&](const std::string& kind) {
            tumorPapers.push_back(static_cast<std::uint32_t>(papers.size()));
            papers.push_back(makePaper("tumor study of " + kind, "tumor in " + kind + " patients"));
        };
        for (int i = 0; i < 12; ++i) addTumor("brain");
        for (int i = 0; i < 9; ++i) addTumor("lung");
        for (int i = 0; i < 5; ++i) addTumor("breast");
        for (int i = 0; i < 4; ++i) addTumor("many");
        for (int i = 0; i < 170; ++i) {
            papers.push_back(makePaper("satellite images", i % 5 == 0 ? "satellite patients rare" : "satellite scene"));
        }
        for (int i = 0; i < 3; ++i) papers.push_back(makePaper("brain imaging", "brain scans"));
        index.build(papers);
    }
};

void testNarrowSuggestsSpecialWordsNotCommonOnes() {
    Fixture f;
    const std::vector<NarrowWord> words = suggestNarrowWords(f.papers, f.index, f.tumorPapers, {"tumor"}, 8);
    CHECK(!words.empty());
    CHECK(words[0].word == "brain");                    // 12 of 30 results, and rare elsewhere
    CHECK(has(words, "lung"));
    CHECK(has(words, "breast"));
    CHECK(!has(words, "tumor"));                        // the query word itself is never suggested
    CHECK(!has(words, "patients"));                     // in EVERY result: cannot narrow anything
    CHECK(!has(words, "study"));                        // also in every result
    CHECK(words[0].inResults == 12);
    CHECK(words[0].lift > 3.0);
}

void testNarrowKeepsWordsInOrderOfUsefulness() {
    Fixture f;
    const std::vector<NarrowWord> words = suggestNarrowWords(f.papers, f.index, f.tumorPapers, {"tumor"}, 8);
    for (std::size_t i = 1; i < words.size(); ++i) {
        CHECK(words[i - 1].inResults >= words[i].inResults || words[i - 1].lift >= words[i].lift);
    }
    const std::vector<NarrowWord> two = suggestNarrowWords(f.papers, f.index, f.tumorPapers, {"tumor"}, 2);
    CHECK(two.size() == 2 && two[0].word == "brain");
    // always the same answer
    CHECK(suggestNarrowWords(f.papers, f.index, f.tumorPapers, {"tumor"}, 8).size() == words.size());
}

void testNarrowEdgeCases() {
    Fixture f;
    CHECK(suggestNarrowWords(f.papers, f.index, {}, {"tumor"}, 8).empty());
    CHECK(suggestNarrowWords(f.papers, f.index, f.tumorPapers, {"tumor"}, 0).empty());
    CHECK(suggestNarrowWords({}, f.index, f.tumorPapers, {}, 8).empty());
    // positions that do not exist are ignored
    std::vector<std::uint32_t> withBad = f.tumorPapers;
    withBad.push_back(999999);
    CHECK(!suggestNarrowWords(f.papers, f.index, withBad, {"tumor"}, 8).empty());
    // a handful of results cannot support any suggestion (needs 3 papers)
    CHECK(suggestNarrowWords(f.papers, f.index, {0, 1}, {"tumor"}, 8).empty());
}

void testTopics() {
    std::vector<Paper> papers;
    // Each field has two "flavours", so a topic word is in about half of the field (a word in nearly
    // every paper of a field is too general to be a topic).
    for (int i = 0; i < 60; ++i) {
        papers.push_back(makePaper(i % 2 == 0 ? "neural networks" : "algorithm design", "deep learning training methods", {"cs"}));
    }
    for (int i = 0; i < 40; ++i) {
        papers.push_back(makePaper(i % 2 == 0 ? "patients treatment" : "therapy cohort", "clinical trial", {"medbio"}));
    }
    for (int i = 0; i < 30; ++i) {
        papers.push_back(makePaper(i % 2 == 0 ? "landsat scenes" : "satellite scenes", "sensing images", {"rs"}));
    }
    for (int i = 0; i < 20; ++i) papers.push_back(makePaper("deep clinical", "study", {"cs", "medbio"}));
    InvertedIndex index;
    index.build(papers);
    const std::vector<DomainTopics> topics = buildTopics(papers, index, 5);
    CHECK(topics.size() == 3);
    CHECK(topics[0].domain == "cs" && topics[1].domain == "medbio" && topics[2].domain == "rs");   // alphabetical
    CHECK(topics[0].paperCount == 80 && topics[1].paperCount == 60 && topics[2].paperCount == 30);
    auto topWords = [&](const DomainTopics& t) {
        std::vector<std::string> w;
        for (const TopicWord& tw : t.words) w.push_back(tw.word);
        return w;
    };
    const std::vector<std::string> rs = topWords(topics[2]);
    CHECK(std::find(rs.begin(), rs.end(), "landsat") != rs.end());
    CHECK(std::find(rs.begin(), rs.end(), "satellit") != rs.end() || std::find(rs.begin(), rs.end(), "satellite") != rs.end());
    const std::vector<std::string> cs = topWords(topics[0]);
    // cs is a big part of this tiny collection, so its words are only mildly special: just check it does not
    // borrow the words of another field
    CHECK(std::find(cs.begin(), cs.end(), "landsat") == cs.end());
    CHECK(std::find(cs.begin(), cs.end(), "patients") == cs.end());
    const std::vector<std::string> med = topWords(topics[1]);
    CHECK(std::find(med.begin(), med.end(), "patients") != med.end() || std::find(med.begin(), med.end(), "patient") != med.end());
    CHECK(std::find(med.begin(), med.end(), "landsat") == med.end());     // a word of another field is not a topic here
    CHECK(topics[0].words.size() <= 5);
    for (const DomainTopics& t : topics) {
        for (const TopicWord& w : t.words) CHECK(w.papers >= 10);
    }
}

void testTopicsEdgeCases() {
    InvertedIndex index;
    CHECK(buildTopics({}, index, 5).empty());
    std::vector<Paper> noDomains = {makePaper("a", "b"), makePaper("c", "d")};
    index.build(noDomains);
    CHECK(buildTopics(noDomains, index, 5).empty());           // no domain column: nothing to browse
    CHECK(buildTopics(noDomains, index, 0).empty());
}

void testRealData() {
    LoadResult loaded;
    try {
        loaded = loadPapers(std::string(DATA_DIR) + "/papers.tsv");
    } catch (const std::exception&) {
        return;
    }
    if (loaded.papers.empty()) return;
    InvertedIndex index;
    index.build(loaded.papers);
    const std::vector<DomainTopics> topics = buildTopics(loaded.papers, index, 24);
    CHECK(topics.size() == 3);
    for (const DomainTopics& t : topics) CHECK(t.words.size() == 24);
}

}  // namespace

int main() {
    testNarrowSuggestsSpecialWordsNotCommonOnes();
    testNarrowKeepsWordsInOrderOfUsefulness();
    testNarrowEdgeCases();
    testTopics();
    testTopicsEdgeCases();
    testRealData();
    return finishTests();
}
