// min_heap.h
// Our own min-heap (a "priority queue"): you can always grab the SMALLEST item quickly.
//
// THE IDEA
//   Picture a family tree drawn as an upside-down tree. The rule: every parent is smaller than
//   (or equal to) its children. So the smallest item is always at the top.
//   We store the tree in a plain array: the children of the item at position i sit at
//   2i+1 and 2i+2, and its parent sits at (i-1)/2. No pointers needed.
//
//   push: add the item at the end, then let it "swim up" while it is smaller than its parent.
//   pop : move the last item to the top, then let it "sink down" while a child is smaller.
//
// SPEED (n = number of items)
//   top      : O(1)
//   push     : O(log n)     (the tree is only log n levels tall)
//   pop      : O(log n)
//   replaceTop : O(log n)
//
// "Smallest" means: smallest according to `less`. With the default it is the usual smallest number.
// Rules: top(), pop() and replaceTop() must not be called on an empty heap (check empty() first).

#pragma once

#include <cstddef>
#include <functional>
#include <utility>
#include <vector>

template <typename T, typename Less = std::less<T>>
class MinHeap {
public:
    explicit MinHeap(Less less = Less()) : less_(std::move(less)) {}

    bool empty() const { return items_.empty(); }
    std::size_t size() const { return items_.size(); }

    // The smallest item.
    const T& top() const { return items_.front(); }

    void push(T value) {
        items_.push_back(std::move(value));
        siftUp(items_.size() - 1);
    }

    // Removes the smallest item.
    void pop() {
        const std::size_t last = items_.size() - 1;
        if (last != 0) {
            items_.front() = std::move(items_[last]);
        }
        items_.pop_back();
        if (!items_.empty()) {
            siftDown(0);
        }
    }

    // Same as pop() followed by push(value), but faster (one sink instead of a sink and a swim).
    // Used by "keep the best k": the worst of the best k leaves, the new one comes in.
    void replaceTop(T value) {
        items_.front() = std::move(value);
        siftDown(0);
    }

private:
    void siftUp(std::size_t i) {
        while (i > 0) {
            const std::size_t parent = (i - 1) / 2;
            if (!less_(items_[i], items_[parent])) {
                break;                       // parent is already smaller: done
            }
            std::swap(items_[i], items_[parent]);
            i = parent;
        }
    }

    void siftDown(std::size_t i) {
        const std::size_t n = items_.size();
        while (true) {
            const std::size_t left = 2 * i + 1;
            if (left >= n) {
                break;                       // no children: done
            }
            const std::size_t right = left + 1;
            const std::size_t smaller = (right < n && less_(items_[right], items_[left])) ? right : left;
            if (!less_(items_[smaller], items_[i])) {
                break;                       // both children are bigger: done
            }
            std::swap(items_[i], items_[smaller]);
            i = smaller;
        }
    }

    std::vector<T> items_;
    Less less_;
};
