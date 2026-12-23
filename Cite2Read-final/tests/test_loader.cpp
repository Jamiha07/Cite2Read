// test_loader.cpp
// Tests for loadPapers(). Each test writes a small file, loads it, and checks the result.

#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>

#include "loader.h"
#include "test_support.h"

namespace {

const char* const kTempFile = "test_loader_temp.tsv";

// Writes `content` to a temp file and loads it. Removes the file afterwards.
LoadResult loadText(const std::string& content) {
    {
        std::ofstream file(kTempFile, std::ios::binary);
        file << content;
    }
    LoadResult result = loadPapers(kTempFile);
    std::remove(kTempFile);
    return result;
}

//   id  year cited refs  title  authors              refs   abstract  domains
const std::string kLine1 = "W1\t2020\t100\t5\tFirst paper\tA1|Ana Khan;A2|Ben Ali\tW2 W3\tSome abstract text\tcs,rs";
const std::string kLine2 = "W2\t2018\t50\t0\tSecond paper\t\t\tOther text\tmedbio";

void testNineColumns() {
    const LoadResult result = loadText(kLine1 + "\n" + kLine2 + "\n");
    CHECK(result.skippedLines == 0);
    CHECK(result.papers.size() == 2);
    if (result.papers.size() != 2) {
        return;
    }
    const Paper& first = result.papers[0];
    CHECK(first.id == "W1" && first.year == 2020 && first.citedBy == 100 && first.refsTotal == 5);
    CHECK(first.title == "First paper");
    CHECK(first.authors.size() == 2 && first.authors[1].id == "A2" && first.authors[1].name == "Ben Ali");
    CHECK(first.refs.size() == 2 && first.refs[0] == "W2" && first.refs[1] == "W3");
    CHECK(first.abstractText == "Some abstract text");
    CHECK(first.domains.size() == 2 && first.domains[0] == "cs" && first.domains[1] == "rs");

    const Paper& second = result.papers[1];
    CHECK(second.authors.empty());                   // empty column means "none", not one empty item
    CHECK(second.refs.empty());
    CHECK(second.domains.size() == 1 && second.domains[0] == "medbio");
}

void testOldEightColumnFile() {
    const LoadResult result = loadText("W1\t2020\t100\t5\tTitle\t\tW2\tText\n");
    CHECK(result.skippedLines == 0);
    CHECK(result.papers.size() == 1);
    CHECK(result.papers.size() == 1 && result.papers[0].domains.empty());
}

void testEmptyDomainColumn() {
    const LoadResult result = loadText("W1\t2020\t100\t5\tTitle\t\t\tText\t\n");
    CHECK(result.papers.size() == 1);
    CHECK(result.papers.size() == 1 && result.papers[0].domains.empty());
}

void testBrokenLinesAreSkippedAndCounted() {
    const std::string content = kLine1 + "\n"
                                "W9\t2020\tnot-a-number\t5\tBad number\t\t\tText\tcs\n"   // year/cites not numeric
                                "only\tthree\tcolumns\n"                                  // wrong column count
                                "\n"                                                      // empty line: ignored
                                + kLine2 + "\n";
    const LoadResult result = loadText(content);
    CHECK(result.papers.size() == 2);
    CHECK(result.skippedLines == 2);                 // the empty line is not counted as broken
}

void testWindowsLineEndings() {
    const LoadResult result = loadText(kLine1 + "\r\n" + kLine2 + "\r\n");
    CHECK(result.papers.size() == 2);
    CHECK(result.papers.size() == 2 && result.papers[1].domains.size() == 1 &&
          result.papers[1].domains[0] == "medbio");   // no stray '\r' glued to the last column
}

void testEmptyFileAndMissingFile() {
    CHECK(loadText("").papers.empty());
    bool threw = false;
    try {
        loadPapers("this_file_does_not_exist.tsv");
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
}

}  // namespace

int main() {
    testNineColumns();
    testOldEightColumnFile();
    testEmptyDomainColumn();
    testBrokenLinesAreSkippedAndCounted();
    testWindowsLineEndings();
    testEmptyFileAndMissingFile();
    return finishTests();
}
