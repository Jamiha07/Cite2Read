// test_inverted_index.cpp
// Tests for InvertedIndex, on four small papers where we know every answer by hand.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "inverted_index.h"
#include "test_support.h"
#include "text_analyzer.h"

namespace {

using Papers = std::vector<std::uint32_t>;

Paper makePaper(const std::string& title, const std::string& abstractText) {
    Paper paper;
    paper.title = title;
    paper.abstractText = abstractText;
    return paper;
}

//  paper 0: title "Tumor detection"   abstract "We detect tumors in images. Tumor tumor."
//  paper 1: title "Image recognition" abstract "Deep learning for image recognition and tumor detection"
//  paper 2: title "Language models"   abstract ""                      (empty abstract)
//  paper 3: title ""                  abstract "the of and"            (only stop words)
std::vector<Paper> samplePapers() {
    return {
        makePaper("Tumor detection", "We detect tumors in images. Tumor tumor."),
        makePaper("Image recognition", "Deep learning for image recognition and tumor detection"),
        makePaper("Language models", ""),
        makePaper("", "the of and"),
    };
}

void testPostingsAndCounts() {
    InvertedIndex index;
    index.build(samplePapers());

    const std::vector<Posting>* tumor = index.postings("tumor");
    CHECK(tumor != nullptr);
    CHECK(tumor != nullptr && tumor->size() == 2);
    if (tumor != nullptr && tumor->size() == 2) {
        CHECK((*tumor)[0].paper == 0 && (*tumor)[0].inTitle == 1 && (*tumor)[0].inAbstract == 3);
        CHECK((*tumor)[1].paper == 1 && (*tumor)[1].inTitle == 0 && (*tumor)[1].inAbstract == 1);
    }

    const std::vector<Posting>* image = index.postings("image");
    CHECK(image != nullptr && image->size() == 2);
    if (image != nullptr && image->size() == 2) {
        CHECK((*image)[0].paper == 0 && (*image)[0].inTitle == 0 && (*image)[0].inAbstract == 1);  // "images"
        CHECK((*image)[1].paper == 1 && (*image)[1].inTitle == 1 && (*image)[1].inAbstract == 1);
    }
}

void testUnknownAndStopWords() {
    InvertedIndex index;
    index.build(samplePapers());
    CHECK(index.postings("xylophone") == nullptr);
    CHECK(index.postings("the") == nullptr);          // stop words are never indexed
    CHECK(index.documentFrequency("xylophone") == 0);
    CHECK(index.documentFrequency("tumor") == 2);
    CHECK(index.documentFrequency("language") == 1);
}

void testDocumentLengths() {
    InvertedIndex index;
    index.build(samplePapers());
    CHECK(index.paperCount() == 4);
    CHECK(index.documentLength(0) == 7);   // tumor detection | detect tumor image tumor tumor
    CHECK(index.documentLength(1) == 8);
    CHECK(index.documentLength(2) == 2);
    CHECK(index.documentLength(3) == 0);   // nothing left after removing stop words
}

void testListsAreSortedAndCountsAgree() {
    InvertedIndex index;
    index.build(samplePapers());
    bool sorted = true;
    std::size_t postings = 0;
    index.forEachTerm([&](const std::string&, const std::vector<Posting>& list) {
        postings += list.size();
        for (std::size_t i = 1; i < list.size(); ++i) {
            if (list[i - 1].paper >= list[i].paper) {
                sorted = false;                   // must be strictly increasing: sorted, no repeats
            }
        }
    });
    CHECK(sorted);
    CHECK(postings == index.postingCount());
}

void testAndSearch() {
    InvertedIndex index;
    index.build(samplePapers());
    CHECK(index.papersContainingAll(analyze("tumor image")) == (Papers{0, 1}));
    CHECK(index.papersContainingAll(analyze("tumor deep")) == (Papers{1}));
    CHECK(index.papersContainingAll(analyze("tumor language")).empty());      // no paper has both
    CHECK(index.papersContainingAll(analyze("tumor xylophone")).empty());     // unknown word
    CHECK(index.papersContainingAll({}).empty());                             // no words at all
    CHECK(index.papersContainingAll(analyze("Tumors")) == (Papers{0, 1}));    // same cleaning as the papers
    CHECK(index.papersContainingAll({"tumor", "tumor"}) == (Papers{0, 1}));   // repeated word is fine
}

void testEmptyCollectionAndRebuild() {
    InvertedIndex index;
    index.build({});
    CHECK(index.paperCount() == 0);
    CHECK(index.vocabularySize() == 0);
    CHECK(index.postings("tumor") == nullptr);

    index.build(samplePapers());
    const std::size_t first = index.postingCount();
    index.build(samplePapers());                      // building again must not double anything
    CHECK(index.postingCount() == first);
    CHECK(index.documentFrequency("tumor") == 2);
}

}  // namespace

int main() {
    testPostingsAndCounts();
    testUnknownAndStopWords();
    testDocumentLengths();
    testListsAreSortedAndCountsAgree();
    testAndSearch();
    testEmptyCollectionAndRebuild();
    return finishTests();
}
