// author_graph.h
// How are two authors connected through the papers they wrote?
//
// THE GRAPH HAS TWO KINDS OF POINTS: authors and papers.
//   An arrow-less line joins an author to every paper they wrote.
//        Ana --- Paper1 --- Ben --- Paper2 --- Cy
//   "Ana and Cy are connected through Paper1, Ben and Paper2."
//
// WHY NOT JUST LINK CO-AUTHORS TO EACH OTHER?
//   A paper with 100 authors would need 100 * 99 / 2 = 4,950 links between them. Over the whole
//   collection, this adds up to about 1.5 million links. With a paper point in the middle, a paper
//   with 100 authors needs only 100 lines (one per author). So we store about 40 times less.
//   The "closeness" of two authors is the same: they are two lines apart through a shared paper.
//
// WEIGHTS: NOT ALL LINES ARE EQUAL
//   Being one of 3 authors on a paper means you really worked together. Being one of 100
//   means very little. So every line has a WEIGHT (a "cost" to walk along it):
//        cost of a line = 1 + (number of authors on the paper - 1) / 10      (whole-number division)
//   Papers with up to 10 authors cost 1 per line, 11 to 20 authors cost 2, and so on.
//   Walking author -> paper -> author costs two lines. A short chain through small teams is
//   therefore "cheaper" than a short chain through one huge consortium paper.
//
// DIJKSTRA: THE CHEAPEST CHAIN
//   Breadth-first search finds the chain with the fewest lines, which is wrong when the lines have
//   different costs. Dijkstra's method finds the cheapest chain:
//     1. The start has cost 0. Every other point has cost "infinity".
//     2. Repeatedly take the not-yet-finished point with the SMALLEST cost known so far.
//        That point's cost is now final (every other route to it must pass through points that
//        cost at least as much, and costs are never negative).
//     3. For each neighbour: if (this point's cost + the line's cost) is smaller than the
//        neighbour's cost so far, update it, and remember "I came from this point".
//   Step 2 needs "give me the smallest quickly": that is what the MIN-HEAP is for.
//   Without a heap, we would scan all points to find the smallest each time (slow).
//   (We never remove an old entry from the heap. When a cheaper route is found we simply push a new
//   entry; old entries are recognised as out of date when popped and skipped.)
//   At the end, we follow the "I came from" notes backwards from the goal to rebuild the chain.
//
// SPEED (V = authors + papers, E = lines)
//   Dijkstra with a heap: O(E log V). Build: O(E). Memory: O(V + E).

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "hash_table.h"
#include "paper.h"
#include "trie.h"

struct AuthorInfo {
    std::string id;
    std::string name;
    std::uint32_t paperCount = 0;   // papers of this author inside the collection
};

// One point on a chain.
struct ChainStep {
    bool isPaper = false;
    std::uint32_t index = 0;   // position in the papers vector (isPaper) or in the author list (otherwise)
};

struct Chain {
    bool found = false;
    long cost = 0;                     // total cost of the chain
    std::vector<ChainStep> steps;      // author, paper, author, paper, ..., author
    std::size_t pointsVisited = 0;     // how many points Dijkstra finished (to show how much work it did)
};

class AuthorGraph {
public:
    // Reads the authors of every paper. Papers are identified by their position in `papers`.
    // The same author appearing twice on one paper counts once.
    explicit AuthorGraph(const std::vector<Paper>& papers);

    std::size_t authorCount() const { return authors_.size(); }
    std::size_t paperCount() const { return authorsOfPaper_.size(); }
    const AuthorInfo& author(std::size_t index) const { return authors_[index]; }
    const std::vector<std::uint32_t>& papersOf(std::size_t author) const { return papersOfAuthor_[author]; }
    const std::vector<std::uint32_t>& authorsOf(std::size_t paper) const { return authorsOfPaper_[paper]; }

    // The position of the author with this id, or nullptr.
    const std::size_t* find(const std::string& id) const { return authorIndexById_.find(id); }

    // Authors whose name contains every typed word (the last word may be unfinished, like "chri").
    // The most prolific first. `limit` is the most to return.
    std::vector<std::uint32_t> search(const std::string& query, std::size_t limit) const;

    // The cheapest chain between two authors (positions). found == false if they are not connected.
    Chain shortestChain(std::size_t from, std::size_t to) const;

    // Cost of one line to or from a paper with this many authors (see the top of the file).
    static long lineCost(std::size_t authorsOnPaper) {
        return 1 + static_cast<long>((authorsOnPaper == 0 ? 0 : authorsOnPaper - 1) / 10);
    }

private:
    std::vector<AuthorInfo> authors_;
    std::vector<std::vector<std::uint32_t>> papersOfAuthor_;   // author -> papers
    std::vector<std::vector<std::uint32_t>> authorsOfPaper_;   // paper -> authors
    HashTable<std::size_t> authorIndexById_;
    // Name words, for searching: word -> sorted list of authors whose name contains it.
    HashTable<std::vector<std::uint32_t>> authorsByNameWord_;
    Trie nameWords_;
};
