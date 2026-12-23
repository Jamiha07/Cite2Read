// web_api.h
// What the web page can ask for. Every function returns JSON text.
// It has no network code: server_main.cpp connects it to the web. That keeps it easy to test.
//
//   search(...)  the ranked results for what the user typed
//   paper(id)    one paper in full (found with our own hash table: id -> position)
//   links(id)    one paper's place in the citation graph: what it cites, who cites it, related papers
//   reading(...) the papers of a topic in a good reading order (foundations first)
//   suggest(p)   autocomplete for the search box
//   authors(q)   find authors by name; connect(a, b) the cheapest chain of co-authorship between two
//   info()       the size of the collection and the domains, used for the filter buttons

#pragma once

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "author_graph.h"
#include "citation_graph.h"
#include "topics.h"
#include "hash_table.h"
#include "inverted_index.h"
#include "paper.h"
#include "search_engine.h"
#include "suggester.h"

// A short preview of `text`: at most about `maxBytes` bytes, cut at a word end, with "..." added
// if something was cut. It never cuts a non-English letter in half (those take 2 to 4 bytes).
std::string makeSnippet(const std::string& text, std::size_t maxBytes);

class WebApi {
public:
    // All three must stay alive as long as the WebApi is used.
    WebApi(const std::vector<Paper>& papers, const InvertedIndex& index, const SearchEngine& engine);

    // sort: "newest", "cited" or "important" (anything else means best match). limit is kept between 1 and 100.
    // fromYear / toYear: 0 means no limit.
    std::string search(const std::string& query, const std::string& domain, const std::string& sort,
                       std::size_t limit, bool requireAllWords, int fromYear = 0, int toYear = 0) const;

    // The best matches for a topic, listed in the order to read them (older foundations first).
    std::string reading(const std::string& query, const std::string& domain, bool requireAllWords, int fromYear = 0,
                        int toYear = 0) const;

    // The most typical words of every field, for the "browse topics" page.
    std::string topics() const;

    // Words that start with what the user has typed so far (the last word of the search box).
    std::string suggest(const std::string& prefix) const;

    // Authors whose name matches the typed words.
    std::string authors(const std::string& query) const;

    // The cheapest chain between two authors, by author id. Returns "" if either id is unknown.
    std::string connect(const std::string& fromId, const std::string& toId) const;

    // Returns "" if there is no paper with this id.
    std::string paper(const std::string& id) const;

    // The papers this one cites, the papers that cite it, and the papers most often cited
    // together with it (all inside our collection). Returns "" if there is no paper with this id.
    std::string links(const std::string& id) const;

    std::string info() const;

private:
    const std::vector<Paper>& papers_;
    const InvertedIndex& index_;
    const SearchEngine& engine_;
    CitationGraph graph_;
    std::vector<double> importance_;     // PageRank score of every paper
    double keyThreshold_ = 2.0;          // a paper at or above this score is a "key paper" (top 5 percent)
    Suggester suggester_;
    std::vector<DomainTopics> topics_;
    AuthorGraph authorGraph_;
    int minYear_ = 0;
    int maxYear_ = 0;    HashTable<std::size_t> positionById_;                          // paper id -> position
    std::vector<std::pair<std::string, std::size_t>> domainSizes_; // biggest first
    std::size_t linkCount_ = 0;
};
