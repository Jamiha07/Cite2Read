// avl_tree.h
// Our own AVL tree: a search tree that keeps itself balanced.
// It maps a key (like a year) to a list of values (like the papers of that year).
//
// THE IDEA
//   A binary search tree keeps smaller keys on the left of a node and bigger keys on the right.
//   To find a key you walk down from the top, going left or right: one step per level.
//   The problem: if keys arrive in order (2010, 2011, 2012, ...) a plain tree becomes a
//   straight line, 7,664 levels tall, and searching is as slow as reading a list.
//
//   AN AVL TREE FIXES THIS. Rule: for every node, the heights of its left and right
//   sides differ by at most 1. After every insert we walk back up and check this rule.
//   If a node breaks it, we ROTATE: we lift one child above its parent, which makes the
//   tall side shorter and the short side taller, without breaking the left-small/right-big order.
//     - single rotation: the tall side is "outside" (left-left or right-right)
//     - double rotation: the tall side is "inside" (left-right or right-left): rotate the child
//       first to turn it into the outside case, then rotate the node
//   Because of this rule the height is always about log2(n) (never more than 1.44 * log2(n)).
//
// RANGE QUERY ("all keys from lo to hi")
//   Start at the top. If the node's key is below lo, everything on its left is too small: skip it.
//   If the key is above hi, skip everything on its right. Otherwise report the node and look at
//   both sides. We only touch the nodes in the range plus about one path of nodes at each end.
//
// SPEED (n = different keys, r = keys found)
//   insert : O(log n)
//   find   : O(log n)
//   range  : O(log n + r)
//   memory : O(n + number of values)

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

template <typename Key, typename Value>
class AvlTree {
public:
    // Adds `value` under `key`. Many values can share one key.
    void insert(const Key& key, Value value) {
        root_ = insertInto(std::move(root_), key, std::move(value));
        ++valueCount_;
    }

    // The values stored under `key`, or nullptr if the key is not there.
    const std::vector<Value>* find(const Key& key) const {
        const Node* node = root_.get();
        while (node != nullptr) {
            if (key < node->key) {
                node = node->left.get();
            } else if (node->key < key) {
                node = node->right.get();
            } else {
                return &node->values;
            }
        }
        return nullptr;
    }

    // Calls action(key, value) for every value whose key is between lo and hi (both included),
    // smallest key first.
    template <typename Action>
    void forEachInRange(const Key& lo, const Key& hi, Action action) const {
        walkRange(root_.get(), lo, hi, action);
    }

    std::size_t keyCount() const { return countKeys(root_.get()); }
    std::size_t valueCount() const { return valueCount_; }
    bool empty() const { return root_ == nullptr; }

    // Number of levels (0 for an empty tree).
    int height() const { return heightOf(root_.get()); }

    // Checks the two rules of the tree. Used by the tests.
    bool isValid() const { return check(root_.get(), nullptr, nullptr) >= 0; }

    // Smallest and biggest key. Only call on a tree that is not empty.
    const Key& minKey() const {
        const Node* node = root_.get();
        while (node->left) node = node->left.get();
        return node->key;
    }
    const Key& maxKey() const {
        const Node* node = root_.get();
        while (node->right) node = node->right.get();
        return node->key;
    }

private:
    struct Node {
        Key key;
        std::vector<Value> values;
        std::unique_ptr<Node> left;
        std::unique_ptr<Node> right;
        int height = 1;
    };
    using NodePtr = std::unique_ptr<Node>;

    static int heightOf(const Node* node) { return node == nullptr ? 0 : node->height; }

    static void updateHeight(Node& node) {
        node.height = 1 + std::max(heightOf(node.left.get()), heightOf(node.right.get()));
    }

    // Positive: the left side is taller. Negative: the right side is taller.
    static int balanceOf(const Node& node) { return heightOf(node.left.get()) - heightOf(node.right.get()); }

    //       y                x
    //      / \              / \.
    //     x   C    ==>     A   y        (A < x < B < y < C stays true)
    //    / \                  / \.
    //   A   B                B   C
    static NodePtr rotateRight(NodePtr y) {
        NodePtr x = std::move(y->left);
        y->left = std::move(x->right);
        updateHeight(*y);
        x->right = std::move(y);
        updateHeight(*x);
        return x;
    }

    // The mirror image of rotateRight.
    static NodePtr rotateLeft(NodePtr x) {
        NodePtr y = std::move(x->right);
        x->right = std::move(y->left);
        updateHeight(*x);
        y->left = std::move(x);
        updateHeight(*y);
        return y;
    }

    // Makes sure the AVL rule holds at this node (one of the sides may have just grown).
    static NodePtr rebalance(NodePtr node) {
        updateHeight(*node);
        const int balance = balanceOf(*node);
        if (balance > 1) {                                   // left side too tall
            if (balanceOf(*node->left) < 0) {                // inside case: straighten it first
                node->left = rotateLeft(std::move(node->left));
            }
            return rotateRight(std::move(node));
        }
        if (balance < -1) {                                  // right side too tall
            if (balanceOf(*node->right) > 0) {
                node->right = rotateRight(std::move(node->right));
            }
            return rotateLeft(std::move(node));
        }
        return node;
    }

    NodePtr insertInto(NodePtr node, const Key& key, Value value) {
        if (node == nullptr) {
            node = std::make_unique<Node>();
            node->key = key;
            node->values.push_back(std::move(value));
            return node;
        }
        if (key < node->key) {
            node->left = insertInto(std::move(node->left), key, std::move(value));
        } else if (node->key < key) {
            node->right = insertInto(std::move(node->right), key, std::move(value));
        } else {
            node->values.push_back(std::move(value));        // same key: no new node, no rebalancing
            return node;
        }
        return rebalance(std::move(node));
    }

    template <typename Action>
    static void walkRange(const Node* node, const Key& lo, const Key& hi, Action& action) {
        if (node == nullptr) {
            return;
        }
        if (lo < node->key) {                                // left side may hold keys >= lo
            walkRange(node->left.get(), lo, hi, action);
        }
        if (!(node->key < lo) && !(hi < node->key)) {        // lo <= key <= hi
            for (const Value& value : node->values) {
                action(node->key, value);
            }
        }
        if (node->key < hi) {                                // right side may hold keys <= hi
            walkRange(node->right.get(), lo, hi, action);
        }
    }

    static std::size_t countKeys(const Node* node) {
        return node == nullptr ? 0 : 1 + countKeys(node->left.get()) + countKeys(node->right.get());
    }

    // Returns the real height, or -1 if a rule is broken somewhere below.
    static int check(const Node* node, const Key* low, const Key* high) {
        if (node == nullptr) {
            return 0;
        }
        if ((low != nullptr && !(*low < node->key)) || (high != nullptr && !(node->key < *high))) {
            return -1;                                       // order rule broken
        }
        const int left = check(node->left.get(), low, &node->key);
        const int right = check(node->right.get(), &node->key, high);
        if (left < 0 || right < 0 || std::abs(left - right) > 1 || node->height != 1 + std::max(left, right)) {
            return -1;                                       // balance rule or stored height wrong
        }
        return 1 + std::max(left, right);
    }

    NodePtr root_;
    std::size_t valueCount_ = 0;
};
