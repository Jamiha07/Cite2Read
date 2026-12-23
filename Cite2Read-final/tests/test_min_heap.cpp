// test_min_heap.cpp
// Tests for MinHeap.

#include <algorithm>
#include <functional>
#include <random>
#include <string>
#include <vector>

#include "min_heap.h"
#include "test_support.h"

namespace {

void testEmpty() {
    MinHeap<int> heap;
    CHECK(heap.empty());
    CHECK(heap.size() == 0);
}

void testSmallestIsAlwaysOnTop() {
    MinHeap<int> heap;
    heap.push(5);
    CHECK(heap.top() == 5);
    heap.push(3);
    CHECK(heap.top() == 3);
    heap.push(8);
    CHECK(heap.top() == 3);
    heap.push(1);
    CHECK(heap.top() == 1);
    CHECK(heap.size() == 4);
    heap.pop();
    CHECK(heap.top() == 3);
    heap.pop();
    CHECK(heap.top() == 5);
    heap.pop();
    CHECK(heap.top() == 8);
    heap.pop();
    CHECK(heap.empty());
}

void testSingleItem() {
    MinHeap<int> heap;
    heap.push(42);
    heap.pop();                                  // popping the only item must work
    CHECK(heap.empty());
    heap.push(7);                                // and the heap must still be usable
    CHECK(heap.top() == 7);
}

void testDuplicatesAndNegatives() {
    MinHeap<int> heap;
    for (const int value : {4, 4, -2, 4, 0, -2, 9}) {
        heap.push(value);
    }
    std::vector<int> out;
    while (!heap.empty()) {
        out.push_back(heap.top());
        heap.pop();
    }
    CHECK(out == (std::vector<int>{-2, -2, 0, 4, 4, 4, 9}));
}

void testPopsInSortedOrderRandom() {
    std::mt19937 random(2024);
    for (int round = 0; round < 50; ++round) {
        const int count = static_cast<int>(random() % 300);
        std::vector<int> values;
        MinHeap<int> heap;
        for (int i = 0; i < count; ++i) {
            const int value = static_cast<int>(random() % 1000) - 500;
            values.push_back(value);
            heap.push(value);
        }
        std::sort(values.begin(), values.end());
        std::vector<int> out;
        while (!heap.empty()) {
            out.push_back(heap.top());
            heap.pop();
        }
        CHECK(out == values);                    // same as sorting, but we only ever looked at the top
    }
}

void testMaxHeapWithGreater() {
    MinHeap<int, std::greater<int>> heap;        // "smallest" now means "biggest"
    for (const int value : {3, 9, 1, 7}) {
        heap.push(value);
    }
    CHECK(heap.top() == 9);
    heap.pop();
    CHECK(heap.top() == 7);
}

void testReplaceTop() {
    MinHeap<int> heap;
    for (const int value : {10, 20, 30, 40}) {
        heap.push(value);
    }
    heap.replaceTop(25);                         // 10 leaves, 25 comes in
    CHECK(heap.size() == 4);
    std::vector<int> out;
    while (!heap.empty()) {
        out.push_back(heap.top());
        heap.pop();
    }
    CHECK(out == (std::vector<int>{20, 25, 30, 40}));
}

void testKeepTheBestK() {
    // The exact trick the search uses: keep the 5 biggest numbers out of 10,000.
    std::mt19937 random(7);
    std::vector<int> values;
    MinHeap<int> heap;                           // top = the smallest of the 5 kept
    for (int i = 0; i < 10000; ++i) {
        const int value = static_cast<int>(random() % 100000);
        values.push_back(value);
        if (heap.size() < 5) {
            heap.push(value);
        } else if (value > heap.top()) {
            heap.replaceTop(value);
        }
    }
    std::sort(values.begin(), values.end(), std::greater<int>());
    values.resize(5);
    std::vector<int> kept;
    while (!heap.empty()) {
        kept.push_back(heap.top());
        heap.pop();
    }
    std::reverse(kept.begin(), kept.end());
    CHECK(kept == values);
}

void testWorksWithStrings() {
    MinHeap<std::string> heap;
    for (const char* word : {"pear", "apple", "fig", "banana"}) {
        heap.push(word);
    }
    CHECK(heap.top() == "apple");
    heap.pop();
    CHECK(heap.top() == "banana");
}

}  // namespace

int main() {
    testEmpty();
    testSmallestIsAlwaysOnTop();
    testSingleItem();
    testDuplicatesAndNegatives();
    testPopsInSortedOrderRandom();
    testMaxHeapWithGreater();
    testReplaceTop();
    testKeepTheBestK();
    testWorksWithStrings();
    return finishTests();
}
