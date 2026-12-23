// test_suggester.cpp
// Tests for Trie, editDistance and Suggester.

#include <string>
#include <vector>

#include "edit_distance.h"
#include "inverted_index.h"
#include "suggester.h"
#include "test_support.h"
#include "trie.h"

namespace {

// ---------------- Trie ----------------

void testTrieBasics() {
    Trie trie;
    CHECK(trie.wordCount() == 0);
    CHECK(!trie.contains("a"));
    CHECK(trie.complete("a", 5).empty());
    trie.insert("tumor", 10);
    trie.insert("tumour", 4);
    trie.insert("tube", 7);
    trie.insert("tube", 8);                          // same word again: weight replaced, not counted twice
    CHECK(trie.wordCount() == 3);
    CHECK(trie.contains("tube") && trie.contains("tumor"));
    CHECK(!trie.contains("tum"));                    // a prefix is not a word unless it was inserted
    CHECK(!trie.contains("tubes"));
    CHECK(trie.weightOf("tube") == 8);
    CHECK(trie.weightOf("nothing") == 0);
}

void testTrieCompleteOrderAndLimit() {
    Trie trie;
    trie.insert("tumor", 10);
    trie.insert("tumour", 4);
    trie.insert("tube", 7);
    trie.insert("tub", 7);
    trie.insert("tumble", 4);
    const std::vector<Completion> t = trie.complete("tu", 10);
    CHECK(t.size() == 5);
    CHECK(t[0].word == "tumor");                     // heaviest first
    CHECK(t[1].word == "tub" && t[2].word == "tube");   // equal weight: alphabetical
    CHECK(t[3].word == "tumble" && t[4].word == "tumour");
    const std::vector<Completion> two = trie.complete("tu", 2);
    CHECK(two.size() == 2 && two[0].word == "tumor" && two[1].word == "tub");
    CHECK(trie.complete("tub", 10).size() == 2);     // the prefix itself is a word
    CHECK(trie.complete("x", 10).empty());
    CHECK(trie.complete("tu", 0).empty());
    CHECK(trie.complete("", 3).size() == 3);         // empty prefix: the 3 heaviest words overall
}

void testTrieUtf8() {
    Trie trie;
    trie.insert("ya\xC5\x9F\xC4\xB1" "l", 3);        // "yaşıl": non-English letters work like any bytes
    CHECK(trie.contains("ya\xC5\x9F\xC4\xB1" "l"));
    CHECK(trie.complete("ya", 5).size() == 1);
}

// ---------------- Edit distance ----------------

void testEditDistance() {
    CHECK(editDistance("tumor", "tumor", 2) == 0);
    CHECK(editDistance("satelite", "satellite", 2) == 1);   // one letter missing
    CHECK(editDistance("tumar", "tumor", 2) == 1);          // one letter replaced
    CHECK(editDistance("tummor", "tumor", 2) == 1);         // one letter too many
    CHECK(editDistance("teh", "the", 2) == 1);              // two neighbours swapped
    CHECK(editDistance("kitten", "sitting", 5) == 3);       // the classic example
    CHECK(editDistance("", "abc", 5) == 3);
    CHECK(editDistance("abc", "", 5) == 3);
    CHECK(editDistance("", "", 2) == 0);
    CHECK(editDistance("abcdef", "uvwxyz", 2) == 3);        // too far: reports maxDistance + 1
    CHECK(editDistance("short", "muchlongerword", 2) == 3); // length alone rules it out
    // symmetric
    CHECK(editDistance("flaw", "lawn", 5) == editDistance("lawn", "flaw", 5));
    // letters, not bytes: one Turkish letter changed is ONE edit
    CHECK(editDistance("ya\xC5\x9F" "l", "yasl", 2) == 1);
}

// ---------------- Suggester ----------------

Paper makePaper(const std::string& title, const std::string& abstractText = "") {
    Paper paper;
    paper.title = title;
    paper.abstractText = abstractText;
    return paper;
}

struct Fixture {
    std::vector<Paper> papers;
    InvertedIndex index;
    Fixture() {
        // "satellite" in 40 papers, "satelite" (typo) in 1, "tumor" in 50, "tumour" in 40 (a real spelling).
        for (int i = 0; i < 40; ++i) papers.push_back(makePaper("satellite imagery study", "tumour"));
        for (int i = 0; i < 50; ++i) papers.push_back(makePaper("tumor detection"));
        papers.push_back(makePaper("satelite typo paper"));
        index.build(papers);
    }
};

void testCompleteUsesPopularity() {
    Fixture f;
    const Suggester suggester(f.index);
    const std::vector<WordSuggestion> found = suggester.complete("tum", 5);
    CHECK(found.size() == 2);
    CHECK(found[0].word == "tumor" && found[0].papers == 50);
    CHECK(found[1].word == "tumour" && found[1].papers == 40);
    CHECK(suggester.complete("", 5).empty());
    CHECK(suggester.complete("zzz", 5).empty());
    const std::vector<WordSuggestion> plural = suggester.complete("tumors", 5);   // plural: falls back to "tumor"
    CHECK(plural.size() == 1 && plural[0].word == "tumor");
}

void testFixTypos() {
    Fixture f;
    const Suggester suggester(f.index);
    CHECK(suggester.fix("satelit").word == "satellite");    // unknown word: 1 edit from a known one
    CHECK(suggester.fix("satelite").word == "satellite");   // known in 1 paper, but 40 times rarer
    CHECK(suggester.fix("satelite").distance == 1);
    CHECK(suggester.fix("tumer").word == "tumor");          // tie in distance: the more common word wins
}

void testFixLeavesGoodWordsAlone() {
    Fixture f;
    const Suggester suggester(f.index);
    CHECK(suggester.fix("tumour").word.empty());            // a real spelling, used in 40 papers
    CHECK(suggester.fix("tumor").word.empty());
    CHECK(suggester.fix("satellite").word.empty());
    CHECK(suggester.fix("xq").word.empty());                // too short to judge
    CHECK(suggester.fix("qwertyuiop").word.empty());        // nothing close
    CHECK(suggester.fix("").word.empty());
}

}  // namespace

int main() {
    testTrieBasics();
    testTrieCompleteOrderAndLimit();
    testTrieUtf8();
    testEditDistance();
    testCompleteUsesPopularity();
    testFixTypos();
    testFixLeavesGoodWordsAlone();
    return finishTests();
}
