// merge_sort.h
// Our own merge sort.
//
// THE IDEA
//   To sort a pile: cut it in half, sort each half (the same way, by cutting again),
//   then MERGE the two sorted halves: look at the top card of each half and always take
//   the smaller one. A pile of 1 card is already sorted, so the cutting stops there.
//
// WHY MERGE SORT AND NOT std::sort HERE?
//   It is STABLE: two items that are equal keep their old order. Our results arrive sorted by
//   relevance. If the user re-sorts them by year, papers from the same year stay in relevance order.
//
// SPEED (n = number of items)
//   time   : O(n log n) in every case (log n levels of cutting, each level merges n items)
//   memory : O(n) extra, for the buffer used while merging

#pragma once

#include <cstddef>
#include <utility>
#include <vector>

namespace merge_sort_detail {

// Sorts items[begin, end) using buffer as scratch space.
template <typename T, typename Less>
void sortRange(std::vector<T>& items, std::vector<T>& buffer, std::size_t begin, std::size_t end, Less& less) {
    if (end - begin < 2) {
        return;                                   // 0 or 1 items: already sorted
    }
    const std::size_t middle = begin + (end - begin) / 2;
    sortRange(items, buffer, begin, middle, less);
    sortRange(items, buffer, middle, end, less);

    // Merge the two sorted halves [begin, middle) and [middle, end).
    std::size_t left = begin;
    std::size_t right = middle;
    std::size_t out = begin;
    while (left < middle && right < end) {
        // Take from the right ONLY if it is strictly smaller. On a tie we take the left one,
        // and that is exactly what keeps the sort stable.
        if (less(items[right], items[left])) {
            buffer[out++] = std::move(items[right++]);
        } else {
            buffer[out++] = std::move(items[left++]);
        }
    }
    while (left < middle) {
        buffer[out++] = std::move(items[left++]);
    }
    while (right < end) {
        buffer[out++] = std::move(items[right++]);
    }
    for (std::size_t i = begin; i < end; ++i) {
        items[i] = std::move(buffer[i]);
    }
}

}  // namespace merge_sort_detail

// Sorts `items` so that less(items[i + 1], items[i]) is never true. Stable.
template <typename T, typename Less>
void mergeSort(std::vector<T>& items, Less less) {
    std::vector<T> buffer(items.size());
    merge_sort_detail::sortRange(items, buffer, 0, items.size(), less);
}
