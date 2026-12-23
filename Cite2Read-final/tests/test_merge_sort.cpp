// test_merge_sort.cpp
// Tests for mergeSort.

#include <algorithm>
#include <functional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "merge_sort.h"
#include "test_support.h"

namespace {

void testEmptyAndSingle() {
    std::vector<int> empty;
    mergeSort(empty, std::less<int>());
    CHECK(empty.empty());

    std::vector<int> single{7};
    mergeSort(single, std::less<int>());
    CHECK(single == (std::vector<int>{7}));
}

void testSmallCases() {
    std::vector<int> two{2, 1};
    mergeSort(two, std::less<int>());
    CHECK(two == (std::vector<int>{1, 2}));

    std::vector<int> three{3, 1, 2};
    mergeSort(three, std::less<int>());
    CHECK(three == (std::vector<int>{1, 2, 3}));
}

void testAlreadySortedAndReversed() {
    std::vector<int> sorted{1, 2, 3, 4, 5, 6, 7};
    mergeSort(sorted, std::less<int>());
    CHECK(sorted == (std::vector<int>{1, 2, 3, 4, 5, 6, 7}));

    std::vector<int> reversed{7, 6, 5, 4, 3, 2, 1};
    mergeSort(reversed, std::less<int>());
    CHECK(reversed == (std::vector<int>{1, 2, 3, 4, 5, 6, 7}));
}

void testDuplicates() {
    std::vector<int> values{5, 1, 5, 1, 3, 3, 5};
    mergeSort(values, std::less<int>());
    CHECK(values == (std::vector<int>{1, 1, 3, 3, 5, 5, 5}));
}

void testDescendingOrder() {
    std::vector<int> values{4, 9, 1, 7};
    mergeSort(values, std::greater<int>());
    CHECK(values == (std::vector<int>{9, 7, 4, 1}));
}

// The reason we chose merge sort: equal items keep their original order.
void testStability() {
    // (year, name): sort by year only. Names with the same year must stay in the order they came in.
    std::vector<std::pair<int, std::string>> papers{
        {2020, "a"}, {2018, "b"}, {2020, "c"}, {2019, "d"}, {2018, "e"}, {2020, "f"}, {2019, "g"},
    };
    mergeSort(papers, [](const auto& x, const auto& y) { return x.first < y.first; });
    const std::vector<std::pair<int, std::string>> expected{
        {2018, "b"}, {2018, "e"}, {2019, "d"}, {2019, "g"}, {2020, "a"}, {2020, "c"}, {2020, "f"},
    };
    CHECK(papers == expected);
}

void testAgainstStdStableSortRandom() {
    std::mt19937 random(99);
    for (int round = 0; round < 100; ++round) {
        const std::size_t count = random() % 400;
        std::vector<std::pair<int, int>> items;    // (key with many ties, original position)
        for (std::size_t i = 0; i < count; ++i) {
            items.emplace_back(static_cast<int>(random() % 20), static_cast<int>(i));
        }
        std::vector<std::pair<int, int>> expected = items;
        const auto byKey = [](const auto& x, const auto& y) { return x.first < y.first; };
        std::stable_sort(expected.begin(), expected.end(), byKey);
        mergeSort(items, byKey);
        CHECK(items == expected);                  // same result, including the order of ties
    }
}

void testLargeInput() {
    std::mt19937 random(5);
    std::vector<int> values(100000);
    for (int& value : values) {
        value = static_cast<int>(random());
    }
    std::vector<int> expected = values;
    std::sort(expected.begin(), expected.end());
    mergeSort(values, std::less<int>());
    CHECK(values == expected);
}

}  // namespace

int main() {
    testEmptyAndSingle();
    testSmallCases();
    testAlreadySortedAndReversed();
    testDuplicates();
    testDescendingOrder();
    testStability();
    testAgainstStdStableSortRandom();
    testLargeInput();
    return finishTests();
}
