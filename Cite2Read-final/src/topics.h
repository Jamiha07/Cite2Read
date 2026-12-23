// topics.h
// The topic browser: before you search anything, show each field's most typical words.
//
// WHERE THE TOPICS COME FROM
//   The data has no topic labels. So we find them: a word is a good topic word for a field when it
//   is common INSIDE the field and much rarer outside it. This is the same LIFT idea as in
//   narrow_by.h, with "the papers of one field" playing the role of "the results":
//        share in the field      = (papers of the field with the word) / (papers of the field)
//        share in the collection = (all papers with the word) / (all papers)
//        lift = share in the field / share in the collection
//   Words are ranked by  share in the field * log(lift), so a topic word must be frequent in the
//   field and special to it. ("study" is frequent but not special; a rare typo is special but not frequent.)
//
//   One more rule: a topic word must show up in TITLES (in at least 5 percent of the papers that contain
//   it), because authors state their topic in the title. Words such as "conclusion", "background" or
//   "funded" belong to one field only because that field writes structured abstracts; they are never in
//   a title, so they are rejected.
//
// HOW WE COUNT
//   The inverted index already lists, for every word, the papers that contain it. So we walk the
//   index once, and for each word count its papers per field. No paper text is read again.
//
// SPEED
//   O(total entries in the index) = one pass over 777,722 entries for our collection. Done once at start-up.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "inverted_index.h"
#include "paper.h"

struct TopicWord {
    std::string word;
    std::uint32_t papers = 0;   // papers of this field that contain the word
};

struct DomainTopics {
    std::string domain;           // "cs", "medbio", "rs", ...
    std::size_t paperCount = 0;   // papers in this field
    std::vector<TopicWord> words; // best first
};

// Up to `perDomain` topic words for each field, fields in alphabetical order.
std::vector<DomainTopics> buildTopics(const std::vector<Paper>& papers, const InvertedIndex& index,
                                      std::size_t perDomain);
