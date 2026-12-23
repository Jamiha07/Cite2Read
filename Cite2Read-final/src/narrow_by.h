// narrow_by.h
// "Narrow by" suggestions: when a search word is vague, suggest words that split the results.
//
// THE PROBLEM
//   Searching "tumor" finds papers about brain tumors, lung tumors, breast tumors, ... The page
//   should offer "brain", "lung", "breast" so you can narrow the search with one click.
//
// THE WRONG IDEA: suggest the words that appear most often in the results.
//   Those are "patients", "study", "results", "analysis". They appear in the results a lot, but
//   they appear everywhere else too, so they tell you nothing about THIS topic.
//
// THE RIGHT IDEA: LIFT
//   For a word, compare two shares:
//     share in the results      = (papers in the results with the word) / (papers in the results)
//     share in the collection   = (papers in the whole collection with the word) / (all papers)
//   LIFT = share in the results / share in the collection.
//   Lift 1 means the word is equally common in the results and everywhere: useless.
//   Lift 10 means the word is 10 times more common in the results than in general: it belongs to
//   this topic. Example: "brain" might be in 30 percent of the "tumor" results but in 2 percent of
//   all papers: lift 15.
//
//   Lift alone prefers very rare words (a word in 2 of 2 results has an enormous lift but helps nobody).
//   So a word must also appear in enough of the results, and we rank by
//        share in the results * log(lift)
//   which rewards words that are BOTH common in the results AND special to them.
//   (A word must also show up in titles, in at least 5 percent of its papers: authors state their topic in
//   the title, so a word that is never in a title, like "proposed", is a poor way to narrow a search.)
//
// WHAT WE LOOK AT
//   The best matches (the page uses up to 500), not the whole collection: it is fast and it is
//   exactly the part of the results that you will read.
//
// SPEED (R = papers looked at, W = words per paper)
//   O(R * W) to count, plus sorting the candidate words. A few milliseconds for 500 papers.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "inverted_index.h"
#include "paper.h"

struct NarrowWord {
    std::string word;
    std::uint32_t inResults = 0;      // papers among the looked-at results that contain the word
    std::uint32_t inCollection = 0;   // papers in the whole collection that contain the word
    double lift = 0.0;
};

// `results` are positions in `papers`. `queryTerms` (already cleaned) are never suggested.
// At most `limit` words, best first.
std::vector<NarrowWord> suggestNarrowWords(const std::vector<Paper>& papers, const InvertedIndex& index,
                                           const std::vector<std::uint32_t>& results,
                                           const std::vector<std::string>& queryTerms, std::size_t limit);
