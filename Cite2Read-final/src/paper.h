// paper.h
// What one paper looks like inside our program.
// It matches the 8 columns of a line in papers.tsv.

#pragma once

#include <string>
#include <vector>

struct Author {
    std::string id;    // "A5001"  (the real identity: two people can share a name)
    std::string name;  // "Ana Khan"
};

struct Paper {
    std::string id;                  // "W2163605009"
    int year = 0;                    // 2017
    int citedBy = 0;                 // citations in the real world
    int refsTotal = 0;               // how many papers it cites in the real world
    std::string title;
    std::vector<Author> authors;
    std::vector<std::string> refs;   // ids of papers it cites (only papers inside our file)
    std::string abstractText;        // "abstract" is a C++ keyword-like word, so we avoid it
    std::vector<std::string> domains;  // like {"cs", "rs"}; empty if the file has no domain column
};
