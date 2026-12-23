// trie.h
// Our own trie (say "try"): a tree of letters. It stores words so that all words
// with the same beginning share the same path.
//
//   words: tumor, tumour, tube
//
//        (start)
//           |
//           t - u - m - o - r *          * = a word ends here
//               |       |
//               |       u - r *
//               |
//               b - e *
//
// WHY: to autocomplete "tum", we walk down t -> u -> m (3 steps, no matter how many
// words exist), and everything below that point is a word that starts with "tum".
// A sorted list needs a binary search; a hash table cannot do prefixes at all.
//
// Each node keeps its children as a small list of (letter, child node). We work on BYTES, so
// words with non-English letters (UTF-8) work too: a Turkish letter is just 2 steps.
//
// Every word has a WEIGHT (here: in how many papers it appears). complete() returns the heaviest
// words below a prefix, so the most useful suggestions come first.
//
// SPEED (L = length of the word, S = number of words below the prefix, k = suggestions wanted)
//   insert   : O(L * children per node)   (at most 256 children, usually fewer than 10)
//   contains : O(L)
//   complete : O(L + size of the subtree below the prefix + S log k)
//   memory   : O(total letters), but words sharing a beginning share the memory

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "min_heap.h"

struct Completion {
    std::string word;
    std::uint32_t weight = 0;
};

class Trie {
public:
    Trie() { nodes_.emplace_back(); }   // node 0 is the empty start

    // Adds a word with a weight. Adding it again replaces the weight.
    void insert(const std::string& word, std::uint32_t weight) {
        std::uint32_t node = 0;
        for (const unsigned char letter : word) {
            node = childOrCreate(node, letter);
        }
        if (!nodes_[node].isWord) {
            nodes_[node].isWord = true;
            ++wordCount_;
        }
        nodes_[node].weight = weight;
    }

    bool contains(const std::string& word) const {
        const std::int64_t node = walk(word);
        return node >= 0 && nodes_[static_cast<std::size_t>(node)].isWord;
    }

    // The weight of a stored word, or 0 if it is not stored.
    std::uint32_t weightOf(const std::string& word) const {
        const std::int64_t node = walk(word);
        return (node >= 0 && nodes_[static_cast<std::size_t>(node)].isWord) ? nodes_[static_cast<std::size_t>(node)].weight : 0;
    }

    // The `limit` heaviest words that start with `prefix` (the prefix itself counts if it is a word).
    // Heaviest first; equal weights in alphabetical order.
    std::vector<Completion> complete(const std::string& prefix, std::size_t limit) const {
        std::vector<Completion> result;
        const std::int64_t start = walk(prefix);
        if (start < 0 || limit == 0) {
            return result;
        }
        // Keep the best `limit` with a min-heap: its top is the WORST of the kept words.
        MinHeap<Completion, bool (*)(const Completion&, const Completion&)> best(isWorse);
        std::string path = prefix;
        collect(static_cast<std::uint32_t>(start), path, limit, best);

        result.resize(best.size());
        for (std::size_t i = result.size(); i > 0; --i) {
            result[i - 1] = best.top();
            best.pop();
        }
        return result;
    }

    std::size_t wordCount() const { return wordCount_; }
    std::size_t nodeCount() const { return nodes_.size(); }

private:
    struct Node {
        std::vector<std::pair<unsigned char, std::uint32_t>> children;   // (letter, index of child node)
        bool isWord = false;
        std::uint32_t weight = 0;
    };

    // True if a is a WORSE suggestion than b: lighter, or equal weight and later in the alphabet.
    static bool isWorse(const Completion& a, const Completion& b) {
        return a.weight != b.weight ? a.weight < b.weight : a.word > b.word;
    }

    std::uint32_t childOrCreate(std::uint32_t node, unsigned char letter) {
        for (const auto& [childLetter, child] : nodes_[node].children) {
            if (childLetter == letter) {
                return child;
            }
        }
        const std::uint32_t created = static_cast<std::uint32_t>(nodes_.size());
        nodes_.emplace_back();                                  // may move nodes_, so use indexes, not references
        nodes_[node].children.emplace_back(letter, created);
        return created;
    }

    // Node reached by following `text` from the start, or -1 if the path does not exist.
    std::int64_t walk(const std::string& text) const {
        std::uint32_t node = 0;
        for (const unsigned char letter : text) {
            bool found = false;
            for (const auto& [childLetter, child] : nodes_[node].children) {
                if (childLetter == letter) {
                    node = child;
                    found = true;
                    break;
                }
            }
            if (!found) {
                return -1;
            }
        }
        return node;
    }

    template <typename Heap>
    void collect(std::uint32_t node, std::string& path, std::size_t limit, Heap& best) const {
        if (nodes_[node].isWord) {
            Completion candidate{path, nodes_[node].weight};
            if (best.size() < limit) {
                best.push(std::move(candidate));
            } else if (isWorse(best.top(), candidate)) {
                best.replaceTop(std::move(candidate));
            }
        }
        for (const auto& [letter, child] : nodes_[node].children) {
            path.push_back(static_cast<char>(letter));
            collect(child, path, limit, best);
            path.pop_back();
        }
    }

    std::vector<Node> nodes_;
    std::size_t wordCount_ = 0;
};
