// test_hash_table.cpp
// Tests for HashTable. Run this program: it prints which checks failed, or "All tests passed".

#include <cstdint>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "hash_table.h"
#include "test_support.h"

namespace {

// A deliberately terrible hash: every key gets the same number, so EVERY key collides.
struct SameHashForEverything {
    std::uint64_t operator()(const std::string&) const { return 42; }
};

void testEmptyTable() {
    HashTable<int> table;
    CHECK(table.empty());
    CHECK(table.size() == 0);
    CHECK(table.find("W1") == nullptr);
    CHECK(!table.contains("W1"));
    CHECK(!table.erase("W1"));
}

void testInsertFindUpdate() {
    HashTable<int> table;
    CHECK(table.insert("W1", 10));       // new key
    CHECK(table.insert("W2", 20));
    CHECK(table.size() == 2);
    CHECK(table.find("W1") != nullptr && *table.find("W1") == 10);
    CHECK(table.find("W2") != nullptr && *table.find("W2") == 20);
    CHECK(table.find("W3") == nullptr);

    CHECK(!table.insert("W1", 99));      // same key again: replaces, does not add
    CHECK(table.size() == 2);
    CHECK(*table.find("W1") == 99);
}

void testEdgeKeys() {
    HashTable<int> table;
    table.insert("", 1);                 // empty key is a valid key
    table.insert("na\xC3\xAFve", 2);     // non-ASCII bytes
    table.insert(std::string(10000, 'x'), 3);  // very long key
    CHECK(*table.find("") == 1);
    CHECK(*table.find("na\xC3\xAFve") == 2);
    CHECK(*table.find(std::string(10000, 'x')) == 3);
    CHECK(table.find("x") == nullptr);
}

void testEraseAndReinsert() {
    HashTable<int> table;
    table.insert("a", 1);
    table.insert("b", 2);
    CHECK(table.erase("a"));
    CHECK(!table.erase("a"));            // already gone
    CHECK(table.size() == 1);
    CHECK(table.find("a") == nullptr);
    CHECK(*table.find("b") == 2);        // the other key is untouched
    table.insert("a", 3);                // can add it back
    CHECK(*table.find("a") == 3);
    CHECK(table.size() == 2);
}

void testGrowth() {
    HashTable<int> table(4);             // start tiny on purpose
    const int count = 20000;
    for (int i = 0; i < count; ++i) {
        table.insert("W" + std::to_string(i), i);
    }
    CHECK(table.size() == static_cast<std::size_t>(count));
    CHECK(table.bucketCount() > 4);                  // it grew
    CHECK(table.loadFactor() <= 0.75);               // and stayed healthy
    bool allFound = true;
    for (int i = 0; i < count; ++i) {
        const int* found = table.find("W" + std::to_string(i));
        if (found == nullptr || *found != i) {
            allFound = false;
        }
    }
    CHECK(allFound);                                 // nothing was lost while growing
    CHECK(table.longestChain() < 20);                // the hash spreads keys well
}

void testAllKeysCollide() {
    HashTable<int, SameHashForEverything> table;
    const int count = 500;
    for (int i = 0; i < count; ++i) {
        table.insert("key" + std::to_string(i), i);
    }
    CHECK(table.size() == static_cast<std::size_t>(count));
    CHECK(table.longestChain() == static_cast<std::size_t>(count));  // all in one chain

    bool allFound = true;
    for (int i = 0; i < count; ++i) {
        const int* found = table.find("key" + std::to_string(i));
        if (found == nullptr || *found != i) {
            allFound = false;
        }
    }
    CHECK(allFound);                                 // still correct, only slower

    for (int i = 0; i < count; i += 2) {
        CHECK(table.erase("key" + std::to_string(i)));
    }
    CHECK(table.size() == static_cast<std::size_t>(count / 2));
    CHECK(table.find("key0") == nullptr);
    CHECK(table.find("key1") != nullptr && *table.find("key1") == 1);
}

void testFindOrInsert() {
    HashTable<int> counts(2);                        // tiny, so it must grow while we count
    for (int round = 0; round < 3; ++round) {
        for (int i = 0; i < 500; ++i) {
            ++counts.findOrInsert("word" + std::to_string(i));   // a new key starts at 0
        }
    }
    CHECK(counts.size() == 500);
    bool allThree = true;
    for (int i = 0; i < 500; ++i) {
        const int* found = counts.find("word" + std::to_string(i));
        if (found == nullptr || *found != 3) {
            allThree = false;
        }
    }
    CHECK(allThree);

    HashTable<std::vector<int>> lists;               // works with lists as values too
    lists.findOrInsert("a").push_back(1);
    lists.findOrInsert("a").push_back(2);
    lists.findOrInsert("b").push_back(3);
    CHECK(lists.size() == 2);
    CHECK(lists.find("a") != nullptr && lists.find("a")->size() == 2);
}

void testForEach() {
    HashTable<int> table;
    for (int i = 0; i < 1000; ++i) {
        table.insert("k" + std::to_string(i), i);
    }
    std::size_t visited = 0;
    long long sum = 0;
    table.forEach([&](const std::string&, int value) {
        ++visited;
        sum += value;
    });
    CHECK(visited == 1000);                          // each entry exactly once
    CHECK(sum == 999LL * 1000 / 2);
}

// Do 200,000 random operations on our table AND on std::unordered_map.
// If the two ever disagree, our table has a bug.
void testAgainstStdUnorderedMap() {
    std::mt19937 random(12345);                      // fixed seed: same run every time
    HashTable<int> ours(2);
    std::unordered_map<std::string, int> reference;
    bool alwaysAgreed = true;

    for (int step = 0; step < 200000; ++step) {
        const std::string key = "W" + std::to_string(random() % 2000);
        const int action = static_cast<int>(random() % 3);
        if (action == 0) {
            const int value = static_cast<int>(random());
            const bool oursNew = ours.insert(key, value);
            const bool refNew = reference.insert_or_assign(key, value).second;
            alwaysAgreed = alwaysAgreed && (oursNew == refNew);
        } else if (action == 1) {
            alwaysAgreed = alwaysAgreed && (ours.erase(key) == (reference.erase(key) == 1));
        } else {
            const int* found = ours.find(key);
            const auto it = reference.find(key);
            if ((found == nullptr) != (it == reference.end())) {
                alwaysAgreed = false;
            } else if (found != nullptr && *found != it->second) {
                alwaysAgreed = false;
            }
        }
    }
    CHECK(alwaysAgreed);
    CHECK(ours.size() == reference.size());
}

}  // namespace

int main() {
    testEmptyTable();
    testInsertFindUpdate();
    testEdgeKeys();
    testEraseAndReinsert();
    testGrowth();
    testAllKeysCollide();
    testFindOrInsert();
    testForEach();
    testAgainstStdUnorderedMap();
    return finishTests();
}
