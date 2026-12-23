// inverted_index.cpp

#include "inverted_index.h"

#include <algorithm>

#include "text_analyzer.h"

namespace {

// Keeps only the papers (from a sorted list of positions) that also appear in `list`.
// Both are sorted, so we walk them side by side, like merging two sorted piles: O(a + b).
std::vector<std::uint32_t> intersect(const std::vector<std::uint32_t>& papers,
                                     const std::vector<Posting>& list) {
    std::vector<std::uint32_t> common;
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < papers.size() && j < list.size()) {
        if (papers[i] < list[j].paper) {
            ++i;
        } else if (list[j].paper < papers[i]) {
            ++j;
        } else {
            common.push_back(papers[i]);
            ++i;
            ++j;
        }
    }
    return common;
}

}  // namespace

void InvertedIndex::build(const std::vector<Paper>& papers) {
    table_ = HashTable<std::vector<Posting>>();
    documentLengths_.assign(papers.size(), 0);
    postingCount_ = 0;

    // We go through papers in order, so every list ends up sorted by paper position,
    // and the paper we are working on is always the LAST entry of a list (if it is there).
    for (std::size_t i = 0; i < papers.size(); ++i) {
        const auto paper = static_cast<std::uint32_t>(i);
        addText(paper, papers[i].title, true);
        addText(paper, papers[i].abstractText, false);
    }
}

void InvertedIndex::addText(std::uint32_t paper, const std::string& text, bool isTitle) {
    for (const std::string& term : analyze(text)) {
        std::vector<Posting>& list = table_.findOrInsert(term);
        if (list.empty() || list.back().paper != paper) {
            list.push_back(Posting{paper, 0, 0});  // first time this paper has this word
            ++postingCount_;
        }
        if (isTitle) {
            ++list.back().inTitle;
        } else {
            ++list.back().inAbstract;
        }
        ++documentLengths_[paper];
    }
}

std::size_t InvertedIndex::documentFrequency(const std::string& term) const {
    const std::vector<Posting>* list = table_.find(term);
    return list == nullptr ? 0 : list->size();
}

std::vector<std::uint32_t> InvertedIndex::papersContainingAll(const std::vector<std::string>& terms) const {
    std::vector<const std::vector<Posting>*> lists;
    for (const std::string& term : terms) {
        const std::vector<Posting>* list = table_.find(term);
        if (list == nullptr) {
            return {};  // one unknown word means no paper can contain all of them
        }
        lists.push_back(list);
    }
    if (lists.empty()) {
        return {};
    }

    // Start with the SHORTEST list: the answer can never be longer than it,
    // so every later step has less to do.
    std::sort(lists.begin(), lists.end(),
              [](const std::vector<Posting>* a, const std::vector<Posting>* b) { return a->size() < b->size(); });

    std::vector<std::uint32_t> result;
    result.reserve(lists[0]->size());
    for (const Posting& posting : *lists[0]) {
        result.push_back(posting.paper);
    }
    for (std::size_t i = 1; i < lists.size() && !result.empty(); ++i) {
        result = intersect(result, *lists[i]);
    }
    return result;
}
