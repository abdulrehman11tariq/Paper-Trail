// BPlusTree.h
// B+ tree inverted index for PaperTrail.
// Maps every token (word) to the sorted list of (FileID, LineID) places it appears.
// Everything is in this one file: each function is written inside its class.
#ifndef BPLUSTREE_H
#define BPLUSTREE_H

#include <string>
#include <iostream>
using namespace std;

// ======================================================================
// Posting: one place a word appears (which document, which line)
// ======================================================================
class Posting {
public:
    int fileID;
    long long lineID;

    Posting() { fileID = 0; lineID = 0; }
    Posting(int f, long long l) { fileID = f; lineID = l; }

    // sort by fileID, then lineID
    bool lessThan(const Posting& p) const {
        if (fileID != p.fileID) return fileID < p.fileID;
        return lineID < p.lineID;
    }

    bool equals(const Posting& p) const {
        return fileID == p.fileID && lineID == p.lineID;
    }
};

// ======================================================================
// Word: a token + its sorted posting list. Only leaves store Words.
// Words are always passed around by pointer (never copied).
// ======================================================================
class Word {
public:
    string text;
    Posting* postings;
    int size;
    int capacity;

    Word(const string& t) {
        text = t;
        size = 0;
        capacity = 4;
        postings = new Posting[capacity];
    }

    ~Word() { delete[] postings; }

    bool isEmpty() const { return size == 0; }

    // sorted insert, duplicates ignored
    void add(int fileID, long long lineID) {
        Posting p(fileID, lineID);
        int pos = 0;
        while (pos < size && postings[pos].lessThan(p)) pos++;
        if (pos < size&& postings[pos].equals(p)) return;   // already there

        if (size == capacity) grow();
        for (int i = size; i > pos; i--) postings[i] = postings[i - 1];   // shift right
        postings[pos] = p;
        size++;
    }

    // remove one posting
    void remove(int fileID, long long lineID) {
        Posting p(fileID, lineID);
        for (int i = 0; i < size; i++) {
            if (postings[i].equals(p)) {
                for (int j = i; j < size - 1; j++) postings[j] = postings[j + 1];   // shift left
                size--;
                return;
            }
        }
    }

    // remove every posting of a file
    void removeFile(int fileID) {
        int write = 0;   // keep only postings of other files, in order
        for (int read = 0; read < size; read++)
            if (postings[read].fileID != fileID) postings[write++] = postings[read];
        size = write;
    }

private:
    void grow() {
        capacity *= 2;
        Posting* bigger = new Posting[capacity];
        for (int i = 0; i < size; i++) bigger[i] = postings[i];
        delete[] postings;
        postings = bigger;
    }
};

// ======================================================================
// StringList: tiny growable list of distinct strings (used for tokens)
// ======================================================================
class StringList {
public:
    string* items;
    int size;
    int capacity;

    StringList() {
        capacity = 8;
        size = 0;
        items = new string[capacity];
    }

    ~StringList() { delete[] items; }

    bool contains(const string& s) const {
        for (int i = 0; i < size; i++)
            if (items[i] == s) return true;
        return false;
    }

    void addUnique(const string& s) {
        if (contains(s)) return;
        if (size == capacity) {
            capacity *= 2;
            string* bigger = new string[capacity];
            for (int i = 0; i < size; i++) bigger[i] = items[i];
            delete[] items;
            items = bigger;
        }
        items[size++] = s;
    }
};

// ======================================================================
// Tokenizer
// ======================================================================
inline bool isTokenChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

// Splits text into distinct lowercase tokens (runs of A-Z, a-z, 0-9).
inline void getDistinctTokens(const string& text, StringList& out) {
    string current = "";
    int n = (int)text.size();
    for (int i = 0; i <= n; i++) {          // i == n acts as a final separator
        if (i < n && isTokenChar(text[i])) {
            char c = text[i];
            if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');   // lowercase
            current += c;
        }
        else if (current != "") {
            out.addUnique(current);
            current = "";
        }
    }
}

// ======================================================================
// Nodes
// ======================================================================
class InternalNodeSet;

// Abstract base: what every node has
class BPlusTreeNode {
public:
    int full;                  // how many keys (internal) or words (leaf) are stored now
    int m;                     // order of the tree
    InternalNodeSet* parent;   // nullptr for the root

    BPlusTreeNode(int order) {
        full = 0;
        m = order;
        parent = nullptr;
    }

    virtual bool isLeaf() = 0;
    virtual ~BPlusTreeNode() {}
};

// Internal node: signpost strings + child pointers
class InternalNodeSet : public BPlusTreeNode {
public:
    string* keys;              // size m   (max m-1, +1 overflow slot)
    BPlusTreeNode** children;  // size m+1 (max m,   +1 overflow slot)

    InternalNodeSet(int order) : BPlusTreeNode(order) {
        keys = new string[m];
        children = new BPlusTreeNode * [m + 1];
        for (int i = 0; i < m + 1; i++) children[i] = nullptr;
    }

    // frees its arrays only; the tree frees the children
    ~InternalNodeSet() {
        delete[] keys;
        delete[] children;
    }

    bool isLeaf() { return false; }

    // inserts a separator key and the child that goes to its right
    void insert(const string& key, BPlusTreeNode* rightChild) {
        int pos = 0;
        while (pos < full && keys[pos] < key) pos++;
        for (int i = full; i > pos; i--) {          // shift keys and right-hand children
            keys[i] = keys[i - 1];
            children[i + 1] = children[i];
        }
        keys[pos] = key;
        children[pos + 1] = rightChild;
        rightChild->parent = this;
        full++;
    }
};

// Leaf node: the real data (Words), linked left to right
class LeafNodeSet : public BPlusTreeNode {
public:
    Word** words;              // size m (max m-1, +1 overflow slot)
    LeafNodeSet* next;
    LeafNodeSet* prev;

    LeafNodeSet(int order) : BPlusTreeNode(order) {
        words = new Word * [m];
        for (int i = 0; i < m; i++) words[i] = nullptr;
        next = nullptr;
        prev = nullptr;
    }

    // frees its Words and its array
    ~LeafNodeSet() {
        for (int i = 0; i < full; i++) delete words[i];
        delete[] words;
    }

    bool isLeaf() { return true; }

    // index of key, or -1
    int find(const string& key) {
        for (int i = 0; i < full; i++)
            if (words[i]->text == key) return i;
        return -1;
    }

    // add a posting to an existing word, or add a new word
    void insert(const string& key, int fileID, long long lineID) {
        int pos = 0;
        while (pos < full && words[pos]->text < key) pos++;

        if (pos < full&& words[pos]->text == key) {   // word already here
            words[pos]->add(fileID, lineID);
            return;
        }
        for (int i = full; i > pos; i--) words[i] = words[i - 1];   // shift right
        words[pos] = new Word(key);
        words[pos]->add(fileID, lineID);
        full++;   // if full == m now, the tree calls handleFull
    }

    // delete the word at idx
    void removeAt(int idx) {
        delete words[idx];
        for (int i = idx; i < full - 1; i++) words[i] = words[i + 1];   // shift left
        words[full - 1] = nullptr;
        full--;
    }
};

// ======================================================================
// The tree
// ======================================================================
class BPlusTree {
private:
    BPlusTreeNode* root;
    int m;
    int minLeafKeys;       // ceil((m-1)/2)
    int minInternalKeys;   // ceil(m/2) - 1

public:
    // ------------------------------------------------------------------
    // Setup and teardown
    // ------------------------------------------------------------------
    BPlusTree(int order) {
        m = (order < 3) ? 3 : order;
        minLeafKeys = m / 2;               // ceil((m-1)/2)
        minInternalKeys = (m + 1) / 2 - 1; // ceil(m/2) children -> one key fewer
        root = new LeafNodeSet(m);
    }

    ~BPlusTree() { destructorHelper(root); }

    // ------------------------------------------------------------------
    // Basic operations
    // ------------------------------------------------------------------
    void insert(const string& key, int fileID, long long lineID) {
        LeafNodeSet* leaf = findLeaf(key);
        leaf->insert(key, fileID, lineID);
        if (leaf->full == m) handleFull(leaf);   // a leaf may hold only m-1
    }

    // Removes one posting; the word itself is deleted only when its list is empty.
    void remove(const string& key, int fileID, long long lineID) {
        Word* w = find(key);
        if (w == nullptr) return;
        w->remove(fileID, lineID);
        if (w->isEmpty()) removeKey(key);
    }

    // nullptr if not there
    Word* find(const string& key) {
        LeafNodeSet* leaf = findLeaf(key);
        int idx = leaf->find(key);
        if (idx == -1) return nullptr;
        return leaf->words[idx];
    }

    // Start at the leaf where prefix would go, then walk right along the leaf links
    // while keys start with prefix. result.add() keeps the merged list sorted and unique.
    void prefixScan(const string& prefix, Word& result) {
        LeafNodeSet* leaf = findLeaf(prefix);
        while (leaf != nullptr) {
            for (int i = 0; i < leaf->full; i++) {
                Word* w = leaf->words[i];
                if (w->text < prefix) continue;                             // before the range
                if (w->text.compare(0, prefix.size(), prefix) != 0) return; // past the range
                for (int j = 0; j < w->size; j++)
                    result.add(w->postings[j].fileID, w->postings[j].lineID);
            }
            leaf = leaf->next;
        }
    }

    // ------------------------------------------------------------------
    // Keeping the index current (called by save / merge / fork / emptybin)
    // ------------------------------------------------------------------
    // InsertLine: add (fileID, lineID) to every distinct token of the text.
    void indexInsertLine(int fileID, long long lineID, const string& text) {
        StringList tokens;
        getDistinctTokens(text, tokens);
        for (int i = 0; i < tokens.size; i++) insert(tokens.items[i], fileID, lineID);
    }

    // DeleteLine: remove (fileID, lineID) from every distinct token of the old text.
    void indexDeleteLine(int fileID, long long lineID, const string& oldText) {
        StringList tokens;
        getDistinctTokens(oldText, tokens);
        for (int i = 0; i < tokens.size; i++) remove(tokens.items[i], fileID, lineID);
    }

    // EditLine: remove from tokens only in the old text, add to tokens only in the new text.
    void indexEditLine(int fileID, long long lineID,
        const string& oldText, const string& newText) {
        StringList oldTokens, newTokens;
        getDistinctTokens(oldText, oldTokens);
        getDistinctTokens(newText, newTokens);

        for (int i = 0; i < oldTokens.size; i++)
            if (!newTokens.contains(oldTokens.items[i]))
                remove(oldTokens.items[i], fileID, lineID);

        for (int i = 0; i < newTokens.size; i++)
            if (!oldTokens.contains(newTokens.items[i]))
                insert(newTokens.items[i], fileID, lineID);
    }

    // fork: every posting of srcID is copied with dstID. No keys are added,
    // so the tree shape does not change.
    void copyFile(int srcID, int dstID) {
        LeafNodeSet* leaf = leftmostLeaf();
        while (leaf != nullptr) {
            for (int i = 0; i < leaf->full; i++) {
                Word* w = leaf->words[i];

                // collect first: adding while scanning would shift the array under us
                int count = 0;
                for (int j = 0; j < w->size; j++)
                    if (w->postings[j].fileID == srcID) count++;
                if (count == 0) continue;

                long long* lines = new long long[count];
                int k = 0;
                for (int j = 0; j < w->size; j++)
                    if (w->postings[j].fileID == srcID) lines[k++] = w->postings[j].lineID;
                for (k = 0; k < count; k++) w->add(dstID, lines[k]);
                delete[] lines;
            }
            leaf = leaf->next;
        }
    }

    // emptybin: remove every posting of fileID. Words that become empty are
    // collected during the walk and deleted afterwards, because deleting during
    // the walk could merge leaves we are still walking through.
    void purgeFile(int fileID) {
        StringList emptied;
        LeafNodeSet* leaf = leftmostLeaf();
        while (leaf != nullptr) {
            for (int i = 0; i < leaf->full; i++) {
                leaf->words[i]->removeFile(fileID);
                if (leaf->words[i]->isEmpty()) emptied.addUnique(leaf->words[i]->text);
            }
            leaf = leaf->next;
        }
        for (int i = 0; i < emptied.size; i++) removeKey(emptied.items[i]);
    }

    // ------------------------------------------------------------------
    // Debug print: one node per line, indented by level
    // ------------------------------------------------------------------
    void print() { printHelper(root, 0); }

private:
    // Post-order: delete all children first, then the node itself.
    void destructorHelper(BPlusTreeNode* node) {
        if (node == nullptr) return;
        if (!node->isLeaf()) {
            InternalNodeSet* in = (InternalNodeSet*)node;
            for (int i = 0; i <= in->full; i++) destructorHelper(in->children[i]);
        }
        delete node;
    }

    // At each signpost: key < keys[i] goes left of it, key >= keys[i] goes right.
    LeafNodeSet* findLeaf(const string& key) {
        BPlusTreeNode* node = root;
        while (!node->isLeaf()) {
            InternalNodeSet* in = (InternalNodeSet*)node;
            int i = 0;
            while (i < in->full && key >= in->keys[i]) i++;
            node = in->children[i];
        }
        return (LeafNodeSet*)node;
    }

    LeafNodeSet* leftmostLeaf() {
        BPlusTreeNode* node = root;
        while (!node->isLeaf()) node = ((InternalNodeSet*)node)->children[0];
        return (LeafNodeSet*)node;
    }

    // ------------------------------------------------------------------
    // Insert side
    // ------------------------------------------------------------------
    // Called when a node has one item too many. Splits it and pushes a key
    // into the parent; if the parent is now too full, repeat one level up.
    void handleFull(BPlusTreeNode* node) {
        if (node == root) {
            if (node->isLeaf()) convertLeafRootToInternal();
            else convertInternalRootToInternal();
            return;
        }

        InternalNodeSet* parent = node->parent;
        if (node->isLeaf()) {
            LeafNodeSet* right = splitLeaf((LeafNodeSet*)node);
            parent->insert(right->words[0]->text, right);   // COPY of right's first key
        }
        else {
            string upKey;
            InternalNodeSet* right = splitInternal((InternalNodeSet*)node, upKey);
            parent->insert(upKey, right);                   // middle key MOVES up
        }

        if (parent->full == m) handleFull(parent);   // an internal node may hold only m-1 keys
    }

    // Left keeps the first m/2 words, right gets the rest. Fixes the leaf links.
    LeafNodeSet* splitLeaf(LeafNodeSet* leaf) {
        LeafNodeSet* right = new LeafNodeSet(m);
        int keep = m / 2;
        for (int i = keep; i < leaf->full; i++) {
            right->words[right->full] = leaf->words[i];
            right->full++;
            leaf->words[i] = nullptr;
        }
        leaf->full = keep;

        right->next = leaf->next;
        if (right->next != nullptr) right->next->prev = right;
        leaf->next = right;
        right->prev = leaf;

        right->parent = leaf->parent;
        return right;
    }

    // The middle key goes up (into upKey) and stays in neither half.
    InternalNodeSet* splitInternal(InternalNodeSet* node, string& upKey) {
        InternalNodeSet* right = new InternalNodeSet(m);
        int mid = node->full / 2;
        upKey = node->keys[mid];

        for (int i = mid + 1; i < node->full; i++) {
            right->keys[right->full] = node->keys[i];
            right->full++;
        }
        int c = 0;
        for (int i = mid + 1; i <= node->full; i++) {   // children after the middle key
            right->children[c] = node->children[i];
            right->children[c]->parent = right;
            node->children[i] = nullptr;
            c++;
        }
        node->full = mid;

        right->parent = node->parent;
        return right;
    }

    // The root is a full leaf: split it and put a new internal root on top.
    void convertLeafRootToInternal() {
        LeafNodeSet* left = (LeafNodeSet*)root;
        LeafNodeSet* right = splitLeaf(left);

        InternalNodeSet* newRoot = new InternalNodeSet(m);
        newRoot->keys[0] = right->words[0]->text;
        newRoot->children[0] = left;
        newRoot->children[1] = right;
        newRoot->full = 1;

        left->parent = newRoot;
        right->parent = newRoot;
        root = newRoot;
    }

    // The root is a full internal node: split it and put a new root on top.
    void convertInternalRootToInternal() {
        InternalNodeSet* left = (InternalNodeSet*)root;
        string upKey;
        InternalNodeSet* right = splitInternal(left, upKey);

        InternalNodeSet* newRoot = new InternalNodeSet(m);
        newRoot->keys[0] = upKey;
        newRoot->children[0] = left;
        newRoot->children[1] = right;
        newRoot->full = 1;

        left->parent = newRoot;
        right->parent = newRoot;
        root = newRoot;
    }

    // ------------------------------------------------------------------
    // Delete side
    // ------------------------------------------------------------------
    void removeKey(const string& key) {
        LeafNodeSet* leaf = findLeaf(key);
        int idx = leaf->find(key);
        if (idx == -1) return;
        leaf->removeAt(idx);
        if (leaf != root && leaf->full < minLeafKeys) handleUnderflow(leaf);
        // (a root leaf may be empty; a stale copy of key may stay as a signpost: that is fine)
    }

    // node has too few items: borrow from a sibling if one can spare,
    // otherwise merge with a sibling (which may make the parent too empty).
    void handleUnderflow(BPlusTreeNode* node) {
        InternalNodeSet* parent = node->parent;
        BPlusTreeNode* left = getLeftSibling(node);
        BPlusTreeNode* right = getRightSibling(node);

        if (left != nullptr && canLend(left)) {
            borrowFromSibling(node, true);
            return;
        }
        if (right != nullptr && canLend(right)) {
            borrowFromSibling(node, false);
            return;
        }

        if (left != nullptr) mergeWithSibling(left, node);   // node is deleted inside
        else mergeWithSibling(node, right);                  // right is deleted inside

        // the parent lost one key
        if (parent == root) {
            if (parent->full == 0) {           // root has a single child: tree gets shorter
                root = parent->children[0];
                root->parent = nullptr;
                delete parent;
            }
        }
        else if (parent->full < minInternalKeys) {
            handleUnderflow(parent);
        }
    }

    int childIndex(InternalNodeSet* parent, BPlusTreeNode* child) {
        for (int i = 0; i <= parent->full; i++)
            if (parent->children[i] == child) return i;
        return -1;
    }

    // Siblings = same parent, right next to each other (never via leaf links).
    BPlusTreeNode* getLeftSibling(BPlusTreeNode* node) {
        if (node->parent == nullptr) return nullptr;
        int i = childIndex(node->parent, node);
        if (i > 0) return node->parent->children[i - 1];
        return nullptr;
    }

    BPlusTreeNode* getRightSibling(BPlusTreeNode* node) {
        if (node->parent == nullptr) return nullptr;
        int i = childIndex(node->parent, node);
        if (i < node->parent->full) return node->parent->children[i + 1];
        return nullptr;
    }

    // Can this node give one item away and still be at or above the minimum?
    bool canLend(BPlusTreeNode* node) {
        if (node->isLeaf()) return node->full > minLeafKeys;
        return node->full > minInternalKeys;
    }

    void borrowFromSibling(BPlusTreeNode* node, bool fromLeft) {
        InternalNodeSet* parent = node->parent;
        int idx = childIndex(parent, node);

        if (node->isLeaf()) {
            LeafNodeSet* leaf = (LeafNodeSet*)node;
            if (fromLeft) {
                // left sibling's LAST word moves to the FRONT of this leaf
                LeafNodeSet* sib = (LeafNodeSet*)parent->children[idx - 1];
                for (int i = leaf->full; i > 0; i--) leaf->words[i] = leaf->words[i - 1];
                leaf->words[0] = sib->words[sib->full - 1];
                sib->words[sib->full - 1] = nullptr;
                sib->full--;
                leaf->full++;
                parent->keys[idx - 1] = leaf->words[0]->text;   // fix the signpost
            }
            else {
                // right sibling's FIRST word moves to the END of this leaf
                LeafNodeSet* sib = (LeafNodeSet*)parent->children[idx + 1];
                leaf->words[leaf->full] = sib->words[0];
                leaf->full++;
                for (int i = 0; i < sib->full - 1; i++) sib->words[i] = sib->words[i + 1];
                sib->words[sib->full - 1] = nullptr;
                sib->full--;
                parent->keys[idx] = sib->words[0]->text;        // fix the signpost
            }
        }
        else {
            InternalNodeSet* in = (InternalNodeSet*)node;
            if (fromLeft) {
                // rotate right through the parent
                InternalNodeSet* sib = (InternalNodeSet*)parent->children[idx - 1];
                for (int i = in->full; i > 0; i--) in->keys[i] = in->keys[i - 1];
                for (int i = in->full + 1; i > 0; i--) in->children[i] = in->children[i - 1];
                in->keys[0] = parent->keys[idx - 1];              // separator comes down
                in->children[0] = sib->children[sib->full];       // sibling's last child moves over
                in->children[0]->parent = in;
                in->full++;
                parent->keys[idx - 1] = sib->keys[sib->full - 1]; // sibling's last key goes up
                sib->children[sib->full] = nullptr;
                sib->full--;
            }
            else {
                // rotate left through the parent
                InternalNodeSet* sib = (InternalNodeSet*)parent->children[idx + 1];
                in->keys[in->full] = parent->keys[idx];           // separator comes down
                in->children[in->full + 1] = sib->children[0];    // sibling's first child moves over
                in->children[in->full + 1]->parent = in;
                in->full++;
                parent->keys[idx] = sib->keys[0];                 // sibling's first key goes up
                for (int i = 0; i < sib->full - 1; i++) sib->keys[i] = sib->keys[i + 1];
                for (int i = 0; i < sib->full; i++) sib->children[i] = sib->children[i + 1];
                sib->children[sib->full] = nullptr;
                sib->full--;
            }
        }
    }

    // Moves everything from right into left (right is directly after left),
    // removes their separator from the parent and deletes right.
    void mergeWithSibling(BPlusTreeNode* left, BPlusTreeNode* right) {
        InternalNodeSet* parent = left->parent;
        int sepIdx = childIndex(parent, left);   // parent->keys[sepIdx] sits between them

        if (left->isLeaf()) {
            LeafNodeSet* L = (LeafNodeSet*)left;
            LeafNodeSet* R = (LeafNodeSet*)right;
            for (int i = 0; i < R->full; i++) {
                L->words[L->full] = R->words[i];
                L->full++;
                R->words[i] = nullptr;
            }
            R->full = 0;                          // so R's destructor deletes no words
            L->next = R->next;
            if (L->next != nullptr) L->next->prev = L;
        }
        else {
            InternalNodeSet* L = (InternalNodeSet*)left;
            InternalNodeSet* R = (InternalNodeSet*)right;
            L->keys[L->full] = parent->keys[sepIdx];   // separator comes down
            L->full++;
            for (int i = 0; i < R->full; i++) L->keys[L->full + i] = R->keys[i];
            for (int i = 0; i <= R->full; i++) {
                L->children[L->full + i] = R->children[i];
                L->children[L->full + i]->parent = L;
                R->children[i] = nullptr;
            }
            L->full += R->full;
            R->full = 0;
        }

        // remove the separator and the pointer to right from the parent
        for (int i = sepIdx; i < parent->full - 1; i++) parent->keys[i] = parent->keys[i + 1];
        for (int i = sepIdx + 1; i < parent->full; i++) parent->children[i] = parent->children[i + 1];
        parent->children[parent->full] = nullptr;
        parent->full--;

        delete right;
    }

    void printHelper(BPlusTreeNode* node, int depth) {
        for (int i = 0; i < depth; i++) cout << "    ";
        cout << "[";
        if (node->isLeaf()) {
            LeafNodeSet* leaf = (LeafNodeSet*)node;
            for (int i = 0; i < leaf->full; i++) {
                if (i > 0) cout << " ";
                cout << leaf->words[i]->text;
            }
            cout << "]" << endl;
        }
        else {
            InternalNodeSet* in = (InternalNodeSet*)node;
            for (int i = 0; i < in->full; i++) {
                if (i > 0) cout << " ";
                cout << in->keys[i];
            }
            cout << "]" << endl;
            for (int i = 0; i <= in->full; i++) printHelper(in->children[i], depth + 1);
        }
    }
};

#endif