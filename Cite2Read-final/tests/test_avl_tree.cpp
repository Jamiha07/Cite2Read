// test_avl_tree.cpp
// Tests for AvlTree: balance, order, duplicates and range queries.

#include <algorithm>
#include <random>
#include <string>
#include <vector>

#include "avl_tree.h"
#include "test_support.h"

namespace {

void testEmpty() {
    AvlTree<int, int> tree;
    CHECK(tree.empty());
    CHECK(tree.height() == 0);
    CHECK(tree.find(5) == nullptr);
    CHECK(tree.isValid());
    int calls = 0;
    tree.forEachInRange(0, 100, [&](int, int) { ++calls; });
    CHECK(calls == 0);
}

void testInsertFindAndDuplicates() {
    AvlTree<int, std::string> tree;
    tree.insert(2020, "a");
    tree.insert(2018, "b");
    tree.insert(2020, "c");
    CHECK(tree.keyCount() == 2);
    CHECK(tree.valueCount() == 3);
    const std::vector<std::string>* found = tree.find(2020);
    CHECK(found != nullptr && *found == (std::vector<std::string>{"a", "c"}));
    CHECK(tree.find(2019) == nullptr);
    CHECK(tree.minKey() == 2018 && tree.maxKey() == 2020);
}

// The case that ruins a plain search tree: keys that arrive in order.
void testSortedInsertsStayBalanced() {
    AvlTree<int, int> tree;
    for (int i = 0; i < 10000; ++i) {
        tree.insert(i, i);
    }
    CHECK(tree.isValid());
    CHECK(tree.height() <= 14);            // log2(10000) is about 13.3; a plain tree would be 10000
    CHECK(tree.keyCount() == 10000);
    AvlTree<int, int> backwards;
    for (int i = 10000; i > 0; --i) {
        backwards.insert(i, i);
    }
    CHECK(backwards.isValid() && backwards.height() <= 14);
}

// Each of the four rotation cases, with the smallest inputs that trigger it.
void testFourRotationCases() {
    for (const std::vector<int>& order : {std::vector<int>{3, 2, 1}, std::vector<int>{1, 2, 3},
                                          std::vector<int>{3, 1, 2}, std::vector<int>{1, 3, 2}}) {
        AvlTree<int, int> tree;
        for (const int key : order) tree.insert(key, key);
        CHECK(tree.isValid());
        CHECK(tree.height() == 2);         // always the same balanced shape, whatever the order
    }
}

void testRandomAgainstPlainSearch() {
    std::mt19937 random(7);
    AvlTree<int, int> tree;
    std::vector<int> keys;
    for (int i = 0; i < 3000; ++i) {
        const int key = 2010 + static_cast<int>(random() % 40);
        keys.push_back(key);
        tree.insert(key, i);
    }
    CHECK(tree.isValid());
    for (int round = 0; round < 100; ++round) {
        int lo = 2005 + static_cast<int>(random() % 50);
        int hi = 2005 + static_cast<int>(random() % 50);
        if (lo > hi) std::swap(lo, hi);
        std::size_t expected = 0;
        for (const int key : keys) {
            if (key >= lo && key <= hi) ++expected;
        }
        std::size_t got = 0;
        int previous = lo;
        bool inOrder = true;
        tree.forEachInRange(lo, hi, [&](int key, int) {
            ++got;
            inOrder = inOrder && key >= previous && key >= lo && key <= hi;
            previous = key;
        });
        CHECK(got == expected);
        CHECK(inOrder);
    }
}

void testRangeEdges() {
    AvlTree<int, int> tree;
    for (const int key : {10, 20, 30}) tree.insert(key, key);
    auto count = [&](int lo, int hi) {
        int n = 0;
        tree.forEachInRange(lo, hi, [&](int, int) { ++n; });
        return n;
    };
    CHECK(count(10, 30) == 3);       // both ends are included
    CHECK(count(11, 29) == 1);
    CHECK(count(31, 40) == 0);
    CHECK(count(0, 9) == 0);
    CHECK(count(30, 10) == 0);       // upside-down range: nothing
    CHECK(count(20, 20) == 1);
}

}  // namespace

int main() {
    testEmpty();
    testInsertFindAndDuplicates();
    testSortedInsertsStayBalanced();
    testFourRotationCases();
    testRandomAgainstPlainSearch();
    testRangeEdges();
    return finishTests();
}
