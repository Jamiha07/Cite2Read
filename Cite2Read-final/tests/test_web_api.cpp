// test_web_api.cpp
// Tests for WebApi: the JSON answers must be valid JSON and contain the right facts.

#include <cstddef>
#include <string>
#include <vector>

#include "inverted_index.h"
#include "json_check.h"
#include "search_engine.h"
#include "test_support.h"
#include "web_api.h"

namespace {

Paper makePaper(const std::string& id, const std::string& title, const std::string& abstractText, int year,
                int citedBy, std::vector<std::string> domains, std::vector<std::string> authorNames,
                std::vector<std::string> refs = {}) {
    Paper paper;
    paper.id = id;
    paper.title = title;
    paper.abstractText = abstractText;
    paper.year = year;
    paper.citedBy = citedBy;
    paper.domains = std::move(domains);
    for (const std::string& name : authorNames) {
        paper.authors.push_back(Author{"A" + name, name});
    }
    paper.refs = std::move(refs);
    return paper;
}

// Titles and abstracts with quotes, a backslash, a line break and Turkish letters:
// the things that break hand-written JSON.
std::vector<Paper> samplePapers() {
    return {
        makePaper("W1", "Satellite \"image\" classification", "We classify satellite images.\nSecond line \\ end", 2018,
                  10, {"rs"}, {"Ana Khan", "Ben Ali", "Cy Raza", "Dee Lee", "Eve Fox"}),
        makePaper("W2", "Ya\xC5\x9Fl\xC4\xB1 Kad\xC4\xB1nlarda satellite", "Turkish title with satellite data", 2020, 5,
                  {"medbio"}, {}, {"W1"}),
        makePaper("W3", "Deep learning for tumor detection", "Deep learning finds tumor regions in scans", 2022, 50,
                  {"cs", "medbio"}, {"Fay Gul"}, {"W1", "W2"}),
    };
}

struct Fixture {
    std::vector<Paper> papers = samplePapers();
    InvertedIndex index;
    SearchEngine engine;
    WebApi api;

    Fixture() : engine((index.build(papers), papers), index), api(papers, index, engine) {}
};

bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

void testSearchGivesValidJson() {
    Fixture f;
    for (const std::string query : {"satellite", "tumor", "deep learning", "xylophone", "", "!!!", "the of"}) {
        const std::string json = f.api.search(query, "", "", 20, false);
        CHECK(isValidJson(json));
    }
}

void testSearchContent() {
    Fixture f;
    const std::string json = f.api.search("satellite", "", "", 20, false);
    CHECK(has(json, "\"query\":\"satellite\""));
    CHECK(has(json, "\"terms\":[\"satellite\"]"));
    CHECK(has(json, "\"total\":2"));
    CHECK(has(json, "\"totalAllDomains\":2"));
    CHECK(has(json, "\"id\":\"W1\""));
    CHECK(has(json, "\"id\":\"W2\""));
    // W3 does not contain the word, so it is not a result (it may appear later, under "expanded")
    CHECK(json.find("\"id\":\"W3\"") == std::string::npos || json.find("\"id\":\"W3\"") > json.find("\"expanded\""));
    CHECK(has(json, "\"matched\":[\"satellite\"]"));
    CHECK(has(json, "\"inTitle\":[\"satellite\"]"));
    CHECK(has(json, "\"micros\":"));
    CHECK(has(json, "\"authorCount\":5"));
    CHECK(has(json, "Satellite \\\"image\\\" classification"));   // the quotes were escaped
    CHECK(has(json, "Ya\xC5\x9Fl\xC4\xB1"));                       // Turkish letters kept
}

void testOnlyThreeAuthorsInResults() {
    Fixture f;
    const std::string json = f.api.search("satellite", "rs", "", 20, false);
    CHECK(has(json, "\"authors\":[\"Ana Khan\",\"Ben Ali\",\"Cy Raza\"]"));
    CHECK(!has(json, "Dee Lee"));
}

void testDomainFilterAndCounts() {
    Fixture f;
    const std::string json = f.api.search("satellite", "rs", "", 20, false);
    CHECK(isValidJson(json));
    CHECK(has(json, "\"total\":1"));
    CHECK(has(json, "\"totalAllDomains\":2"));
    CHECK(has(json, "{\"key\":\"rs\",\"count\":1}"));
    CHECK(has(json, "{\"key\":\"medbio\",\"count\":1}"));
}

void testSortAndLimitAndBadInput() {
    Fixture f;
    const std::string newest = f.api.search("satellite", "", "newest", 20, false);
    CHECK(newest.find("\"id\":\"W2\"") < newest.find("\"id\":\"W1\""));     // 2020 before 2018
    const std::string oldFirstByCites = f.api.search("satellite", "", "cited", 20, false);
    CHECK(oldFirstByCites.find("\"id\":\"W1\"") < oldFirstByCites.find("\"id\":\"W2\""));   // 10 before 5

    const std::string one = f.api.search("satellite", "", "", 1, false);
    CHECK(has(one, "\"total\":2"));
    CHECK(!(has(one, "\"id\":\"W1\"") && has(one, "\"id\":\"W2\"")));         // only one result card
    CHECK(isValidJson(f.api.search("satellite", "", "nonsense-sort", 0, false)));      // limit 0 is raised to 1
    CHECK(isValidJson(f.api.search("satellite", "", "", 1000000, false)));             // huge limit is capped
    CHECK(isValidJson(f.api.search("satellite", "no-such-domain", "", 20, false)));
    CHECK(has(f.api.search("satellite", "no-such-domain", "", 20, false), "\"results\":[]"));
}

void testVeryLongAndOddQueries() {
    Fixture f;
    CHECK(isValidJson(f.api.search(std::string(5000, 'a'), "", "", 20, false)));
    CHECK(isValidJson(f.api.search("quote\" back\\slash \n newline", "", "", 20, false)));
    // 200 bytes cut in the middle of a 2-byte letter must not produce broken text
    CHECK(isValidJson(f.api.search(std::string(199, 'a') + "\xC5\x9F" + std::string(50, 'b'), "", "", 20, false)));
}

void testPaperDetails() {
    Fixture f;
    const std::string json = f.api.paper("W1");
    CHECK(isValidJson(json));
    CHECK(has(json, "\"id\":\"W1\""));
    CHECK(has(json, "\"abstract\":\"We classify satellite images.\\nSecond line \\\\ end\""));
    CHECK(has(json, "Eve Fox"));                                 // all authors, not only the first 3
    CHECK(has(json, "\"refsInCollection\":0"));
    CHECK(has(f.api.paper("W3"), "\"refsInCollection\":2"));
    CHECK(f.api.paper("W999").empty());                          // unknown id
    CHECK(f.api.paper("").empty());
}

void testLinks() {
    Fixture f;
    // W1 is cited by W2 and W3 and cites nothing. W2 cites W1 and is cited by W3. W3 cites both.
    const std::string w1 = f.api.links("W1");
    CHECK(isValidJson(w1));
    CHECK(has(w1, "\"id\":\"W1\""));
    CHECK(has(w1, "\"cites\":{\"total\":0,\"items\":[]}"));
    CHECK(has(w1, "\"citedBy\":{\"total\":2"));
    CHECK(has(w1, "\"withinOneStep\":2"));
    CHECK(has(w1, "\"withinTwoSteps\":2"));
    // W3 cites W1 and W2; W2 also cites W1, so W1 is "cited here" twice and is listed first.
    const std::string w3 = f.api.links("W3");
    CHECK(isValidJson(w3));
    CHECK(has(w3, "\"cites\":{\"total\":2"));
    CHECK(has(w3, "\"citedBy\":{\"total\":0,\"items\":[]}"));
    CHECK(w3.find("\"id\":\"W1\"", w3.find("\"cites\"")) < w3.find("\"id\":\"W2\"", w3.find("\"cites\"")));
    CHECK(f.api.links("W999").empty());
    CHECK(f.api.links("").empty());
    // the search results carry the two counts for the buttons
    const std::string search = f.api.search("satellite", "", "", 20, false);
    CHECK(has(search, "\"cites\":"));
    CHECK(has(search, "\"citedIn\":"));
    CHECK(isValidJson(search));
}

void testCitationExpansion() {
    Fixture f;
    // W3 cites both results (W1 and W2) but never says "satellite": it is found through the citations.
    const std::string json = f.api.search("satellite", "", "", 20, false);
    CHECK(isValidJson(json));
    const std::size_t expanded = json.find("\"expanded\":[");
    CHECK(expanded != std::string::npos);
    CHECK(json.find("\"id\":\"W3\"", expanded) != std::string::npos);
    CHECK(has(json, "\"linkedTo\":2"));
    // The domain filter applies to the extra papers too: W3 is cs + medbio, so "rs" must not show it.
    const std::string rs = f.api.search("satellite", "rs", "", 20, false);
    CHECK(isValidJson(rs));
    CHECK(rs.find("\"id\":\"W3\"") == std::string::npos);
    CHECK(has(f.api.search("xylophone", "", "", 20, false), "\"expanded\":[]"));
}

void testYearFilter() {
    Fixture f;      // W1 is 2018, W2 is 2020, W3 is 2022
    const std::string from2019 = f.api.search("satellite", "", "", 20, false, 2019, 0);
    CHECK(isValidJson(from2019));
    CHECK(has(from2019, "\"total\":1"));
    CHECK(has(from2019, "\"id\":\"W2\""));
    const std::string until2018 = f.api.search("satellite", "", "", 20, false, 0, 2018);
    CHECK(has(until2018, "\"total\":1"));
    CHECK(has(until2018, "\"id\":\"W1\""));
    CHECK(has(f.api.search("satellite", "", "", 20, false, 2018, 2020), "\"total\":2"));
    CHECK(has(f.api.search("satellite", "", "", 20, false, 2030, 2040), "\"total\":0"));
    CHECK(has(f.api.search("satellite", "", "", 20, false, 2019, 2018), "\"total\":0"));   // upside-down range
    // the counts for the field buttons follow the years too
    CHECK(has(from2019, "\"totalAllDomains\":1"));
}

void testImportantSortAndKeyMark() {
    Fixture f;      // W1 is cited by W2 and W3, W2 only by W3: W1 is the most important
    const std::string json = f.api.search("satellite", "", "important", 20, false);
    CHECK(isValidJson(json));
    CHECK(json.find("\"id\":\"W1\"") < json.find("\"id\":\"W2\""));
    CHECK(has(json, "\"key\":"));
}

void testSortsReorderTheBestMatches() {
    Fixture f;      // W1 is 2018 and W2 is 2020: both contain "satellite"
    const std::string relevance = f.api.search("satellite", "", "", 20, false);
    const std::string newest = f.api.search("satellite", "", "newest", 20, false);
    CHECK(isValidJson(newest));
    CHECK(newest.find("\"id\":\"W2\"") < newest.find("\"id\":\"W1\""));          // 2020 before 2018
    CHECK(has(newest, "\"total\":2"));                                               // same matches as before
    const std::string cited = f.api.search("satellite", "", "cited", 20, false);
    CHECK(isValidJson(cited));
    CHECK(has(cited, "\"total\":2"));
    // asking for fewer than there are: the first paper is the NEWEST of all matches, not of the first one found
    const std::string one = f.api.search("satellite", "", "newest", 1, false);
    CHECK(has(one, "\"id\":\"W2\""));
    CHECK(!has(one, "\"id\":\"W1\""));
    CHECK(has(relevance, "\"maxResults\":200"));
    CHECK(has(f.api.search("satellite", "", "", 100000, false), "\"maxResults\":200"));   // an absurd limit is clamped
}

void testDidYouMean() {
    Fixture f;
    const std::string typo = f.api.search("satelite", "", "", 20, false);
    CHECK(isValidJson(typo));
    CHECK(has(typo, "\"didYouMean\":{\"query\":\"satellite\""));
    CHECK(has(typo, "{\"from\":\"satelite\",\"to\":\"satellite\"}"));
    CHECK(!has(f.api.search("satellite", "", "", 20, false), "didYouMean"));
    CHECK(isValidJson(f.api.search("", "", "", 20, false)));
}

void testReadingOrder() {
    Fixture f;      // W2 cites W1, so W1 is read first
    const std::string json = f.api.reading("satellite", "", false);
    CHECK(isValidJson(json));
    CHECK(has(json, "\"shown\":2"));
    CHECK(has(json, "\"linksUsed\":1"));
    CHECK(has(json, "\"stages\":2"));
    CHECK(has(json, "\"loops\":0"));
    CHECK(json.find("\"id\":\"W1\"") < json.find("\"id\":\"W2\""));
    CHECK(isValidJson(f.api.reading("", "", false)));
    CHECK(isValidJson(f.api.reading("xylophone", "", false)));
    CHECK(has(f.api.reading("xylophone", "", false), "\"steps\":[]"));
    CHECK(has(f.api.reading("satellite", "", false, 2019, 0), "\"shown\":1"));
}

void testSuggest() {
    Fixture f;
    const std::string json = f.api.suggest("sat");
    CHECK(isValidJson(json));
    CHECK(has(json, "\"word\":\"satellite\""));
    CHECK(has(f.api.suggest("SAT"), "\"word\":\"satellite\""));          // case does not matter
    CHECK(has(f.api.suggest("s"), "\"suggestions\":[]"));                 // too short to suggest
    CHECK(has(f.api.suggest(""), "\"suggestions\":[]"));
    CHECK(isValidJson(f.api.suggest(std::string(5000, 'a'))));
    CHECK(isValidJson(f.api.suggest("\"\\\n")));
}

void testAuthorsAndConnect() {
    Fixture f;
    const std::string found = f.api.authors("fay");
    CHECK(isValidJson(found));
    CHECK(has(found, "\"name\":\"Fay Gul\""));
    CHECK(has(found, "Deep learning for tumor detection"));                // an example paper
    CHECK(has(f.api.authors("zzz"), "\"authors\":[]"));
    CHECK(isValidJson(f.api.authors("")));

    const std::string chain = f.api.connect("AAna Khan", "ABen Ali");      // both on W1: Ana - W1 - Ben
    CHECK(isValidJson(chain));
    CHECK(has(chain, "\"found\":true"));
    CHECK(has(chain, "\"cost\":2"));
    CHECK(has(chain, "\"type\":\"paper\""));
    CHECK(has(f.api.connect("AAna Khan", "AFay Gul"), "\"found\":false"));    // Fay is on another paper
    CHECK(f.api.connect("nobody", "AAna Khan").empty());
    CHECK(f.api.connect("AAna Khan", "").empty());
}

void testStep17Fields() {
    Fixture f;
    const std::string json = f.api.search("satellite", "", "", 20, false);
    CHECK(isValidJson(json));
    CHECK(has(json, "\"narrowBy\":[]"));            // 2 matches are too few to suggest anything
    CHECK(has(json, "\"narrowSample\":0"));
    CHECK(has(json, "\"phrase\":false"));           // one word: there is no phrase
    CHECK(isValidJson(f.api.search("", "", "", 20, false)));
    CHECK(has(f.api.search("", "", "", 20, false), "\"narrowBy\":[]"));

    const std::string topics = f.api.topics();
    CHECK(isValidJson(topics));
    CHECK(has(topics, "\"topics\":["));
    CHECK(has(topics, "\"domain\":\"cs\""));
    CHECK(has(topics, "\"domain\":\"medbio\""));
    CHECK(has(topics, "\"domain\":\"rs\""));
}

void testInfo() {
    Fixture f;
    const std::string json = f.api.info();
    CHECK(isValidJson(json));
    CHECK(has(json, "\"papers\":3"));
    CHECK(has(json, "\"links\":3"));
    CHECK(has(json, "\"minYear\":2018"));
    CHECK(has(json, "\"maxYear\":2022"));
    CHECK(has(json, "\"authors\":6"));
    CHECK(has(json, "{\"key\":\"medbio\",\"name\":\"Medicine & Biology\",\"count\":2}"));
    CHECK(has(json, "{\"key\":\"rs\",\"name\":\"Remote Sensing\",\"count\":1}"));
    CHECK(has(json, "{\"key\":\"cs\",\"name\":\"Computer Science\",\"count\":1}"));
}

void testSnippet() {
    CHECK(makeSnippet("", 10).empty());
    CHECK(makeSnippet("short", 10) == "short");
    CHECK(makeSnippet("exactly ten", 11) == "exactly ten");
    // cut at a word end
    CHECK(makeSnippet("alpha beta gamma delta", 12) == "alpha beta...");
    // a long word with no spaces is cut where it is, and gets "..."
    CHECK(makeSnippet("abcdefghijklmnopqrstuvwxyz", 10) == "abcdefghij...");
    // never in the middle of a 2-byte letter: "a" + (2 bytes) + ... cut at 2 would split the letter
    const std::string turkish = "a\xC5\x9F" "bcdef";               // a, s-cedilla (2 bytes), b, c, d, e, f
    CHECK(makeSnippet(turkish, 2) == "a...");
    CHECK(makeSnippet(turkish, 3) == "a\xC5\x9F...");
    // 3-byte and 4-byte letters
    const std::string longLetters = "\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC";   // three euro signs
    CHECK(makeSnippet(longLetters, 5) == "\xE2\x82\xAC...");
    CHECK(isValidJson("\"" + makeSnippet("\xF0\x9F\x98\x80\xF0\x9F\x98\x80\xF0\x9F\x98\x80", 6) + "\""));
}

}  // namespace

int main() {
    testSearchGivesValidJson();
    testSearchContent();
    testOnlyThreeAuthorsInResults();
    testDomainFilterAndCounts();
    testSortAndLimitAndBadInput();
    testVeryLongAndOddQueries();
    testPaperDetails();
    testLinks();
    testCitationExpansion();
    testYearFilter();
    testImportantSortAndKeyMark();
    testSortsReorderTheBestMatches();
    testDidYouMean();
    testReadingOrder();
    testStep17Fields();
    testSuggest();
    testAuthorsAndConnect();
    testInfo();
    testSnippet();
    return finishTests();
}
