// test_text_analyzer.cpp
// Tests for analyze(): the function that cleans text into search terms.

#include <string>
#include <vector>

#include "test_support.h"
#include "text_analyzer.h"

namespace {

using Terms = std::vector<std::string>;

void testBasicWords() {
    CHECK(analyze("Deep Learning for Tumor Detection") == (Terms{"deep", "learning", "tumor", "detection"}));
}

void testEmptyAndJunk() {
    CHECK(analyze("").empty());
    CHECK(analyze("   \t\n ").empty());
    CHECK(analyze("!!! ... ,,, ---").empty());
}

void testStopWordsAndShortWords() {
    CHECK(analyze("the of and in to").empty());       // all stop words
    CHECK(analyze("a b c x y z").empty());            // single letters
    CHECK(analyze("The cat and the hat") == (Terms{"cat", "hat"}));
}

void testPunctuationSplitsWords() {
    CHECK(analyze("deep-learning, (CNN); tumor/cancer.") == (Terms{"deep", "learning", "cnn", "tumor", "cancer"}));
    CHECK(analyze("COVID-19") == (Terms{"covid", "19"}));
}

void testPlurals() {
    CHECK(analyze("tumors") == (Terms{"tumor"}));
    CHECK(analyze("studies") == (Terms{"study"}));
    CHECK(analyze("images") == (Terms{"image"}));
    // words that only LOOK like plurals must stay as they are
    CHECK(analyze("analysis") == (Terms{"analysis"}));
    CHECK(analyze("virus") == (Terms{"virus"}));
    CHECK(analyze("class") == (Terms{"class"}));
    CHECK(analyze("gas") == (Terms{"gas"}));
}

void testQueryAndPaperAgree() {
    // The whole point of using one function for both sides:
    CHECK(analyze("Tumors") == analyze("tumor"));
    CHECK(analyze("SATELLITE Images") == analyze("satellite image"));
}

void testNonEnglishLettersStayInOnePiece() {
    // "Yasli Kadinlarda" with Turkish letters, written as UTF-8 bytes
    const std::string text = "Ya\xC5\x9Fl\xC4\xB1 Kad\xC4\xB1nlarda";
    CHECK(analyze(text) == (Terms{"ya\xC5\x9Fl\xC4\xB1", "kad\xC4\xB1nlarda"}));
}

void testRepeatedWordsAreKept() {
    // Counting how often a word appears is the index's job, so analyze keeps repeats.
    CHECK(analyze("tumor tumor Tumor") == (Terms{"tumor", "tumor", "tumor"}));
}

}  // namespace

int main() {
    testBasicWords();
    testEmptyAndJunk();
    testStopWordsAndShortWords();
    testPunctuationSplitsWords();
    testPlurals();
    testQueryAndPaperAgree();
    testNonEnglishLettersStayInOnePiece();
    testRepeatedWordsAreKept();
    return finishTests();
}
