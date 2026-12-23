// hash_table.h
// Our own hash table: it maps a string key (like a paper id "W2163605009") to a value.
//
// HOW IT WORKS (the idea, in 4 lines)
//   1. We keep an array of "buckets".
//   2. A hash function turns the key into a big number. number % bucketCount = bucket index.
//   3. Two keys can land in the same bucket (a COLLISION). We handle it by "chaining":
//      each bucket holds a small list of all the entries that landed there.
//   4. When the table gets crowded (load factor too high), we double the buckets and
//      move every entry to its new bucket ("rehash"). This keeps the chains short.
//
// SPEED (n = number of entries)
//   insert / find / erase : O(1) on average, O(n) in the worst case (everything in one bucket)
//   grow (rehash)         : O(n), but it happens rarely (the size doubles each time),
//                           so inserting is still O(1) on average ("amortized")
//   memory                : O(n)

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// FNV-1a: a simple, well-known string hash.
// Why not "add up the letters"? Because "ab" and "ba" would collide, and so would
// thousands of other keys. FNV-1a mixes every byte in, so similar keys spread out.
struct Fnv1aHash {
    std::uint64_t operator()(const std::string& key) const {
        std::uint64_t hash = 14695981039346656037ULL;  // official FNV start value
        for (const unsigned char byte : key) {
            hash ^= byte;
            hash *= 1099511628211ULL;                  // official FNV prime
        }
        return hash;
    }
};

// Hasher is a parameter so that tests can plug in a terrible hash and prove
// that collisions are handled correctly.
template <typename Value, typename Hasher = Fnv1aHash>
class HashTable {
public:
    explicit HashTable(std::size_t initialBuckets = 16)
        : buckets_(initialBuckets == 0 ? 1 : initialBuckets) {}

    // Adds the key, or replaces its value if the key already exists.
    // Returns true if the key is new, false if an old value was replaced.
    bool insert(const std::string& key, Value value) {
        std::size_t index = indexOf(key);
        for (Entry& entry : buckets_[index]) {
            if (entry.key == key) {
                entry.value = std::move(value);
                return false;
            }
        }
        if (needsToGrow()) {
            grow();
            index = indexOf(key);  // the bucket count changed, so the index changed too
        }
        buckets_[index].push_back(Entry{key, std::move(value)});
        ++size_;
        return true;
    }

    // Returns the value of the key. If the key is new, it is created with a default value
    // (0, empty list, ...) first. Handy for counting and for building lists.
    // WARNING: the returned reference is only valid until the next insert or findOrInsert,
    // because growing the table moves the entries. Use it right away.
    Value& findOrInsert(const std::string& key) {
        std::size_t index = indexOf(key);
        for (Entry& entry : buckets_[index]) {
            if (entry.key == key) {
                return entry.value;
            }
        }
        if (needsToGrow()) {
            grow();
            index = indexOf(key);
        }
        buckets_[index].push_back(Entry{key, Value{}});
        ++size_;
        return buckets_[index].back().value;
    }

    // Returns a pointer to the value, or nullptr if the key is not there.
    // (A pointer means "not found" needs no exception and no fake value.)
    Value* find(const std::string& key) {
        return const_cast<Value*>(std::as_const(*this).find(key));
    }

    const Value* find(const std::string& key) const {
        for (const Entry& entry : buckets_[indexOf(key)]) {
            if (entry.key == key) {
                return &entry.value;
            }
        }
        return nullptr;
    }

    bool contains(const std::string& key) const { return find(key) != nullptr; }

    // Removes the key. Returns true if it was there.
    bool erase(const std::string& key) {
        std::vector<Entry>& chain = buckets_[indexOf(key)];
        for (std::size_t i = 0; i < chain.size(); ++i) {
            if (chain[i].key == key) {
                if (i + 1 != chain.size()) {
                    chain[i] = std::move(chain.back());  // order inside a chain does not matter
                }
                chain.pop_back();
                --size_;
                return true;
            }
        }
        return false;
    }

    // Calls action(key, value) once for every entry. The order is not defined.
    template <typename Action>
    void forEach(Action action) const {
        for (const std::vector<Entry>& chain : buckets_) {
            for (const Entry& entry : chain) {
                action(entry.key, entry.value);
            }
        }
    }

    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    std::size_t bucketCount() const { return buckets_.size(); }
    double loadFactor() const { return static_cast<double>(size_) / static_cast<double>(buckets_.size()); }

    // Length of the longest chain. A healthy table keeps this small.
    std::size_t longestChain() const {
        std::size_t longest = 0;
        for (const std::vector<Entry>& chain : buckets_) {
            if (chain.size() > longest) {
                longest = chain.size();
            }
        }
        return longest;
    }

private:
    struct Entry {
        std::string key;
        Value value;
    };

    // Grow when entries / buckets would go above this. 0.75 is the usual choice:
    // chains stay short, and we do not waste too much empty space.
    static constexpr double kMaxLoadFactor = 0.75;

    bool needsToGrow() const {
        return static_cast<double>(size_ + 1) > kMaxLoadFactor * static_cast<double>(buckets_.size());
    }

    std::size_t indexOf(const std::string& key) const {
        return static_cast<std::size_t>(hasher_(key) % buckets_.size());
    }

    // Double the buckets and put every entry into its new bucket.
    void grow() {
        std::vector<std::vector<Entry>> bigger(buckets_.size() * 2);
        for (std::vector<Entry>& chain : buckets_) {
            for (Entry& entry : chain) {
                const std::size_t index = static_cast<std::size_t>(hasher_(entry.key) % bigger.size());
                bigger[index].push_back(std::move(entry));
            }
        }
        buckets_ = std::move(bigger);
    }

    std::vector<std::vector<Entry>> buckets_;
    std::size_t size_ = 0;
    Hasher hasher_;
};
