// loader.h
// Reads papers.tsv and gives back a list of Paper objects.

#pragma once

#include <string>
#include <vector>

#include "paper.h"

struct LoadResult {
    std::vector<Paper> papers;
    int skippedLines = 0;  // lines that were broken (wrong column count, bad number)
};

// Throws std::runtime_error if the file cannot be opened.
LoadResult loadPapers(const std::string& path);
