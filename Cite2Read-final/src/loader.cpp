// loader.cpp
// Turns each line of papers.tsv into a Paper.
//
// A line has 9 columns separated by a TAB:
//   id  year  cited_by  n_refs_total  title  authors  refs  abstract  domains
// authors look like  A1|Ana Khan;A2|Ben Ali
// refs    look like  W2 W9 W44
// domains look like  cs,rs
// Older files with only 8 columns (no domains) are still accepted.

#include "loader.h"

#include <cstddef>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

// "a\tb\t\tc" split on '\t' gives {"a", "b", "", "c"}. Empty pieces are kept,
// because an empty column (for example, a paper with no refs) must still count as a column.
std::vector<std::string> split(const std::string& text, char separator) {
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (true) {
        const std::size_t end = text.find(separator, start);
        if (end == std::string::npos) {
            parts.push_back(text.substr(start));
            return parts;
        }
        parts.push_back(text.substr(start, end - start));
        start = end + 1;
    }
}

// Same as split, but throws away empty pieces. Used for lists, where "" means "no items".
std::vector<std::string> splitList(const std::string& text, char separator) {
    std::vector<std::string> items;
    for (std::string& piece : split(text, separator)) {
        if (!piece.empty()) {
            items.push_back(std::move(piece));
        }
    }
    return items;
}

std::vector<Author> parseAuthors(const std::string& column) {
    std::vector<Author> authors;
    for (const std::string& item : splitList(column, ';')) {
        const std::size_t bar = item.find('|');
        if (bar == std::string::npos) {
            continue;  // not "id|name", ignore it
        }
        authors.push_back({item.substr(0, bar), item.substr(bar + 1)});
    }
    return authors;
}

// Returns false if the line is broken. The paper is only filled in when it returns true.
bool parseLine(const std::string& line, Paper& paper) {
    std::vector<std::string> columns = split(line, '\t');
    if (columns.size() != 8 && columns.size() != 9) {
        return false;
    }
    try {
        paper.year = std::stoi(columns[1]);
        paper.citedBy = std::stoi(columns[2]);
        paper.refsTotal = std::stoi(columns[3]);
    } catch (const std::exception&) {  // not a number
        return false;
    }
    paper.id = std::move(columns[0]);
    paper.title = std::move(columns[4]);
    paper.authors = parseAuthors(columns[5]);
    paper.refs = splitList(columns[6], ' ');
    paper.abstractText = std::move(columns[7]);
    if (columns.size() == 9) {
        paper.domains = splitList(columns[8], ',');
    }
    return true;
}

}  // namespace

LoadResult loadPapers(const std::string& path) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("cannot open file: " + path);
    }

    LoadResult result;
    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();  // Windows line ending
        }
        if (line.empty()) {
            continue;
        }
        Paper paper;
        if (parseLine(line, paper)) {
            result.papers.push_back(std::move(paper));
        } else {
            ++result.skippedLines;
        }
    }
    return result;
}
