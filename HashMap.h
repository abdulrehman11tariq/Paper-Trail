#pragma once
#include <string>
#include <cstdint>
using namespace std;

// ======================================================================
// Hash functions (Section 3.3)
// ======================================================================

// integers: (id * 2654435761) mod 2^32  -- the cast to uint32_t does the mod
inline uint32_t hashKey(uint64_t id) {
    return (uint32_t)(id * 2654435761ULL);
}

// strings: FNV-1a 32-bit -- uint32_t wraps, so the mod 2^32 is automatic
inline uint32_t hashKey(const string& s) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < (int)s.size(); i++) {
        h ^= (unsigned char)s[i];
        h *= 16777619u;
    }
    return h;
}

// ======================================================================
// HashMap<T>: separate chaining.
//   T is what we store, usually a pointer (SAVL_Node*, TreeNode*, Commit*).
//   The identifier is either a number (LineID, FileID, CommitID)
//   or a string (path, word). One map uses only one kind.
//   As a set (blocked words, shingles, touched set) use HashMap<bool>
//   and ignore the value.
//
//   buckets is ONE block of numBuckets nodes. Each one is a dummy head
//   (it holds no data); the real chain starts at buckets[i].Next.
//
//   buckets[0]: [head] -> null
//   buckets[1]: [head] -> L1 -> L9 -> null
//   buckets[2]: [head] -> L2 -> L10 -> null
// ======================================================================
template <typename T>
class HashMap {

    class HashMapNode {
    public:
        T Value;               // the pointer to the real data
        uint64_t ID;           // identifier when the key is a number
        string Name;           // identifier when the key is a string
        bool isString;         // which of the two is used
        HashMapNode* Next;

        HashMapNode() {        // used for the dummy heads
            Value = T();
            ID = 0;
            isString = false;
            Next = nullptr;
        }
    };

    HashMapNode* buckets;      // numBuckets dummy heads, side by side
    int numBuckets;
    int count;                 // real entries stored

    // ---------- small helpers, one per key type ----------

    bool sameKey(HashMapNode* n, uint64_t id) const {
        return !n->isString && n->ID == id;
    }
    bool sameKey(HashMapNode* n, const string& name) const {
        return n->isString && n->Name == name;
    }

    void setKey(HashMapNode* n, uint64_t id) {
        n->ID = id;
        n->isString = false;
    }
    void setKey(HashMapNode* n, const string& name) {
        n->Name = name;
        n->isString = true;
    }

    // bucket of a node that is already stored (needed by rehash)
    int bucketOf(HashMapNode* n, int buckCount) const {
        uint32_t h = n->isString ? hashKey(n->Name) : hashKey(n->ID);
        return (int)(h % (uint32_t)buckCount);
    }

    // the node just BEFORE the one with this key (so remove can unlink it),
    // or nullptr if the key is not there
    template <typename K>
    HashMapNode* findPrev(const K& key) const {
        int b = (int)(hashKey(key) % (uint32_t)numBuckets);
        HashMapNode* prev = &buckets[b];         // start at the dummy head
        while (prev->Next != nullptr) {
            if (sameKey(prev->Next, key)) return prev;
            prev = prev->Next;
        }
        return nullptr;
    }

    // double the buckets and move every node to its new chain.
    // Nodes are relinked, not copied, and keep their order (old bucket 0
    // first, each chain front to back), always appended at the end.
    void rehash() {
        int newCount = numBuckets * 2;
        HashMapNode* newBuckets = new HashMapNode[newCount];

        for (int i = 0; i < numBuckets; i++) {
            HashMapNode* cur = buckets[i].Next;
            while (cur != nullptr) {
                HashMapNode* nx = cur->Next;     // save before relinking

                HashMapNode* tail = &newBuckets[bucketOf(cur, newCount)];
                while (tail->Next != nullptr) tail = tail->Next;
                tail->Next = cur;
                cur->Next = nullptr;

                cur = nx;
            }
        }

        delete[] buckets;                        // only the old dummy heads
        buckets = newBuckets;
        numBuckets = newCount;
    }

public:

    HashMap(int numBuckets = 8) {
        if (numBuckets < 1) numBuckets = 1;
        this->numBuckets = numBuckets;
        count = 0;
        buckets = new HashMapNode[numBuckets];   // all heads start with Next = null
    }

    ~HashMap() {
        clear();
        delete[] buckets;
    }

    HashMap(const HashMap&) = delete;
    HashMap& operator=(const HashMap&) = delete;

    // ---------- the operations. K is uint64_t (IDs) or string ----------

    // pointer to the stored value, or nullptr if the key is not there
    template <typename K>
    T* find(const K& key) {
        HashMapNode* prev = findPrev(key);
        if (prev == nullptr) return nullptr;
        return &prev->Next->Value;
    }

    template <typename K>
    bool contains(const K& key) const {
        return findPrev(key) != nullptr;
    }

    // adds at the END of the chain; if the key exists, only updates the value.
    // Rehash when count / numBuckets > 0.75 (written as count*4 > numBuckets*3
    // so no decimals are needed).
    template <typename K>
    void insert(const K& key, const T& value) {
        T* existing = find(key);
        if (existing != nullptr) {
            *existing = value;
            return;
        }

        int b = (int)(hashKey(key) % (uint32_t)numBuckets);
        HashMapNode* tail = &buckets[b];
        while (tail->Next != nullptr) tail = tail->Next;

        HashMapNode* n = new HashMapNode();
        setKey(n, key);
        n->Value = value;
        tail->Next = n;
        count++;

        if (count * 4 > numBuckets * 3) rehash();
    }

    // true if something was removed. Does NOT delete what Value points to.
    template <typename K>
    bool remove(const K& key) {
        HashMapNode* prev = findPrev(key);
        if (prev == nullptr) return false;

        HashMapNode* gone = prev->Next;
        prev->Next = gone->Next;                 // unlink
        delete gone;
        count--;
        return true;
    }

    // delete every node, keep the bucket array
    void clear() {
        for (int i = 0; i < numBuckets; i++) {
            HashMapNode* cur = buckets[i].Next;
            while (cur != nullptr) {
                HashMapNode* nx = cur->Next;
                delete cur;
                cur = nx;
            }
            buckets[i].Next = nullptr;
        }
        count = 0;
    }

    int size() const { return count; }
    int bucketCount() const { return numBuckets; }
};