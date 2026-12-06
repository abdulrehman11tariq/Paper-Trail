#pragma once
#include <iostream>
#include <cstring>
#include <string>
#include <cstdint>   // this is required for storing a 64 bit integer
#include "BloomFilter.h"
#include "BPlusTree.h"
#include "RingQueue.h"
#include "Stack.h"
#include "SAVL.h"
#include "HashMap.h"
using namespace std;

// we use commit dag so that we can go back in previous states of the document like log and view
// we can merge branches, that is merge
// we can make a branch, fork

// commitDAG remembers every single version of a particular document

// we need to know that a commit does NOT save the whole document every time, but rather
// what it does is that it saves the change since the last view, and that is stored as a list of operations
// operations are like "insert .. at .. etc", and each operation would have a unique lineID
// we have to keep LineIDs for unique differentiation, otherwise errors chances are 

// one change to a document
struct OP {

    char type;          // I insert or D delete or E edit
    uint64_t LineId;    // the line this op is about
    uint64_t anchorID;  // insert goes after this line and 0 means the top
    // delete keeps the line that was above it
    string oldAuthor;   // delete and edit
    string NewAuthor;   // insert and edit
    string oldText;     // delete and edit
    string newText;     // insert and edit

    OP() {

        type = 'I';
        LineId = 0;
        anchorID = 0;
        oldAuthor = "";
        NewAuthor = "";
        oldText = "";
        newText = "";

    }

};

// every commit filter is 4 kb which is 32768 bits with k equal to 3
const uint64_t COMMIT_BLOOM_BITS = 32768;
const int COMMIT_BLOOM_K = 3;

// one save point in the history
struct Commit {

    int CommitID;
    Commit* parent1;     // nullptr for a root commit
    Commit* parent2;     // only a merge commit has this
    int tick; // this is just a timer.... like for every single command type sh, used by props and ls modified
    int depth;           // how far a commit is from root
    RingQueue<OP> ops;   // the changes saved here
    int refCount;        // child commits plus document heads pointing here
    int stampA;          // marks for the common ancestor search
    int stampB;
    // stampA and stampB are used for common ancestor calculations
    BloomFilter filter;
    Commit(int id, int t) : filter(COMMIT_BLOOM_BITS, COMMIT_BLOOM_K) {
        
        CommitID = id;
        parent1 = nullptr;
        parent2 = nullptr;
        tick = t;
        depth = 0;
        refCount = 0;
        stampA = 0;
        stampB = 0;

    }

    Commit(const Commit&) = delete;
    Commit& operator=(const Commit&) = delete;
    // parent 1 is used for tracking the previous commits, otherwise going back to old text wint be possilbe
    // parent 2 is used for merging
};


OP makeInsert(uint64_t lineId, uint64_t anchorID, string text, string author) {

    OP op;               // default constructor sets everything to empty
    op.type = 'I';
    op.LineId = lineId;
    op.anchorID = anchorID;
    op.newText = text;
    op.NewAuthor = author;
    return op;

}

OP makeDelete(uint64_t lineId, uint64_t anchorID, string text, string author) {

    OP myop;
    myop.type = 'D';
    myop.LineId = lineId;
    myop.anchorID = anchorID;
    myop.oldText = text;
    myop.oldAuthor = author;

    return myop;
}

OP makeEdit(uint64_t lineId, string oldText, string newText, string oldAuthor, string newAuthor) {

    OP op;
    op.type = 'E';
    op.LineId = lineId;
    op.oldText = oldText;
    op.newText = newText;
    op.oldAuthor = oldAuthor;
    op.NewAuthor = newAuthor;
    return op;

}

OP inverseOf(OP op) {

    // every operation has an inverse, so we will take the inverse of the parameter passed to us
    // insert becomes delete
    // Delete becomes Insert, using the stored line above as the anchor
    //Edit becomes an Edit with old and new swapped

    if (op.type == 'I') {

        return makeDelete(op.LineId,op.anchorID,op.newText,op.NewAuthor);

    }
    else if (op.type == 'D') {

        return makeInsert(op.LineId, op.anchorID, op.oldText, op.oldAuthor);

    }
    else  {

        return makeEdit(op.LineId, op.newText, op.oldText, op.NewAuthor, op.oldAuthor);

    }

}

SAVL_Node* helper(SAVL_Node* root, uint64_t id) {

    if (root == nullptr) { return nullptr; }

    if (root->lineID == id) { return root; }

    SAVL_Node* lc = helper(root->left_child, id);
    SAVL_Node* rc = helper(root->right_child, id);

    if (lc) { return lc; }
    if (rc) { return rc; }

    // but if neither left is there nor right then return nullptr
    return nullptr;
}


// savl node is one line whereas savl is the WHOLE document
SAVL_Node* findLine(SAVL& t, uint64_t id) {

    SAVL_Node* myptr = helper(t.Root, id);

    return myptr;
}

// applies one op to the text of a document
// t can be the open document or a fresh tree for view or a working copy for merge
void applyOp(SAVL& t, OP op) {

    if (op.type == 'I') {

        // the new line does not exist yet so we look up the line it goes after
        SAVL_Node* anchor = nullptr; // nullptr means the very top

        if (op.anchorID != 0) {

            anchor = findLine(t, op.anchorID);

            if (anchor == nullptr) {

                anchor = t.last(); // the anchor is gone so put it at the end

            }

        }

        t.insert(anchor, op.LineId, op.newText, op.NewAuthor);

    }
    else if (op.type == 'D') {

        SAVL_Node* mynode = findLine(t, op.LineId);

        if (mynode != nullptr) {

            t.erase(mynode); // only delete if the line is really there

        }

    }
    else {

        SAVL_Node* mynode = findLine(t, op.LineId);

        if (mynode != nullptr) {

            t.edit(mynode, op.newText, op.NewAuthor);

        }

    }

}

class CommitDAG {

private:

    Commit** table;    // table[id] is commit c<id> or nullptr
    int capacity;
    int idx;           // the next commit id and it starts at 1
    int stampcount;

    // makes the table bigger and sets the new slots to nullptr
    void growTable(int newsize) {

        int oldtrack = capacity;
        Commit** t = new Commit * [newsize];

        for (int i = 0; i < oldtrack; i++) {

            t[i] = table[i];

        }

        for (int i = oldtrack; i < newsize; i++) {

            t[i] = nullptr;

        }

        delete[] table;
        table = t;
        capacity = newsize;

    }

    // the only place a commit is created so its id always matches its slot
    Commit* makeNewCommit(int tick) {
        // tick means when was the commit made, like at what time (t=1 or t=2 etc.)

        if (idx >= capacity) {

            growTable(capacity * 2);

        }

        Commit* c = new Commit(idx, tick);
        table[idx] = c;
        idx++;
        return c;

    }

    // adds every word of a line to a filter
    void addWords(BloomFilter& f, string text) {

        StringList words;
        getDistinctTokens(text, words);

        for (int i = 0; i < words.size; i++) {

            f.add(words.items[i]);

        }

    }

    // inserts and edits bring new words and deletes bring none
    void addOpWords(BloomFilter& f, OP op) {

        if (op.type == 'I' || op.type == 'E') {

            addWords(f, op.newText);

        }

    }

public:

    CommitDAG(int a) {

        if (a < 2) a = 2; // slot 0 is never used so keep at least 2
        capacity = a;
        table = new Commit * [capacity];

        for (int i = 0; i < capacity; i++) {

            table[i] = nullptr;

        }

        idx = 1;
        stampcount = 0;

    }

    ~CommitDAG() {

        for (int i = 0; i < capacity; i++) {

            delete table[i]; // deleting nullptr is safe

        }

        delete[] table;
        table = nullptr;

    }

    CommitDAG(const CommitDAG&) = delete;
    CommitDAG& operator=(const CommitDAG&) = delete;

    // the commit with this id or nullptr if there is none
    Commit* getMyCommit(int id) {

        if (id < 1 || id >= capacity) return nullptr;
        return table[id];

    }

    int parseId(string name) {

        if (name[0] != 'c') { return -1; }

        // otherwise we extract the number after the c
        int ans = 0;

        int i = 1;
        while (name[i] != '\0') {

            ans = (ans * 10) + (name[i] - '0');
            i++;
        }

        return ans;

    }


    Commit* makeRoot(int tick) {

        Commit* myroot = makeNewCommit(tick); // gets the next id and goes in the table
        myroot->refCount = 1;                 // the new document head points here
        return myroot;

    }

    // turns the staged ops into a new commit after head
   // returns the new commit which becomes the document head
    Commit* save(Commit* head, RingQueue<OP>& staged, int tick) {

        // a new empty commit with the next id
        Commit* c = makeNewCommit(tick);

        // link it after the old head
        c->parent1 = head;
        c->depth = head->depth + 1;

        // start with every word the parent already had
        c->filter.copyFrom(head->filter);

        // copy every staged op and add its new words
        // we have to copy all of the changes into the new commit
        for (int i = 0; i < staged.getSize(); i++) {

            c->ops.push(staged.get(i));
            addOpWords(c->filter, staged.get(i));

        }

        c->refCount = 1;    // the document head now points here

        return c;

    }

    // a merge commit that joins two branches
// applied holds only the ops the merge really applied
// returns the new commit which becomes the target document head
    Commit* saveMerge(Commit* targetHead, Commit* incomingHead, RingQueue<OP>& applied, int tick) {

        // a new empty commit with the next id
        Commit* c = makeNewCommit(tick);

        // two parents
        c->parent1 = targetHead;
        c->parent2 = incomingHead;

        // depth is one more than the deeper parent
        int d1 = targetHead->depth;
        int d2 = incomingHead->depth;

        if (d1 > d2) {

            c->depth = d1 + 1;

        }
        else {

            c->depth = d2 + 1;

        }

        // words of both parents together
        // yaar this is used why? cuz 
        // now new commit is made, we need to know its parent commit stuff, so copy the bloom filter of c1 

        c->filter.copyFrom(targetHead->filter);
        c->filter.orWith(incomingHead->filter);

        // copy the applied ops and add their new words
        for (int i = 0; i < applied.getSize(); i++) {

            c->ops.push(applied.get(i));
            addOpWords(c->filter, applied.get(i));

        }

        // reference counts
        targetHead->refCount++;    // it has a child now
        targetHead->refCount--;    // the target document head moved away from it
        incomingHead->refCount++;  // it has a child now and its own document still points at it
        c->refCount = 1;           // the target document head now points here

        return c;
        // refcount is basically how many things are pointing at the commit
    }

    void releaseHead(Commit* head) {

        // this function purpose is basically, whenever a document is deleted, all of the relevant commits specific to the doc 
        // shall meet their fate

        MyStack rr(16); // assume for 16 capacity, can be any number
        if (head)
            head->refCount--;
        else
            return;

        if (head->refCount > 0) { return; } // this means that some other doc might need it as some other commit is depending on it, 
        // so DONT delete

        if (head == nullptr) { return; }
        rr.push(head->CommitID);

        while (!rr.isEmpty()) {

            int id = rr.peek(); rr.pop();

            Commit* temp = table[id];

            Commit* p1 = temp->parent1;
            Commit* p2 = temp->parent2;
            table[id] = nullptr;
            delete temp;

            if ( p1 && p1->refCount > 0) { --p1->refCount; }
            if (p2 && p2->refCount > 0) { --p2->refCount; }

            if (p1 && p1->refCount == 0) { rr.push(p1->CommitID); }
            if (p2 && p2->refCount == 0) { rr.push(p2->CommitID); }

        }
    }

    void addHead(Commit* head) {

        // this records a new commit for a particular document

        // this is simple, this means that now one more document points to this commit, so just increment the refcount
        head->refCount++;
    }

    bool isCommitChain(Commit* head, Commit* target) {

        // this is for the <view> commit command
        // like c1 <- c2 <- c3
        // and if (c2,c1), so it would return true as we can go c2 and then c1
        // same is the concept for the fork type shi

        while (head != nullptr) {

            if (head == target) { return true; }

            head = head->parent1;

        }

        return false;

    }

    void recoverDoc(SAVL& t, Commit* target) {

        // what this function does is to replay a part of the document when it was at the target commit

        // to see the target commit, start with an empty doc and build ur way up to target commit using the taable of commits
         // however the chain is c1 <- c2 <- c3
        // so to recover the doc, we need a stack as the chain is parentwise

        // t is the empty document passed 

        MyStack myst(17);

        while (target != nullptr) {

            myst.push(target->CommitID);

            target = target->parent1;
        }


        while (!myst.isEmpty()) {

            int id = myst.peek(); myst.pop();

            Commit* temp = table[id];

            for (int i = 0; i < temp->ops.getSize(); i++) {
                // for this particular commit, add ALL of the operations
                applyOp(t, temp->ops.get(i));

            }

        }


    }

    // marks every ancestor of start through both parents
   // which is A or B and says which mark to use
   // every newly marked id is also put in visited
    void stampAncestors(Commit* start, char which, RingQueue<int>& visited) {

        MyStack todo(16);
        todo.push(start->CommitID);

        while (!todo.isEmpty()) {

            int id = todo.peek(); todo.pop();
            Commit* temp = table[id];

            // skip a commit already marked in this search
            // after a merge the same commit can be reached by two paths
            if (which == 'A') {

                if (temp->stampA == stampcount) { continue; }
                temp->stampA = stampcount;

            }
            else {

                if (temp->stampB == stampcount) { continue; }
                temp->stampB = stampcount;

            }

            visited.push(temp->CommitID);

            // both parents because merged in history is history too
            if (temp->parent1 != nullptr) { todo.push(temp->parent1->CommitID); }
            if (temp->parent2 != nullptr) { todo.push(temp->parent2->CommitID); }

        }

    }

    // true if a should replace best as the common ancestor
    // the deeper commit wins and on equal depth the lower id wins
    bool betterLca(Commit* a, Commit* best) {

        if (best == nullptr) { return true; } // nothing picked yet

        if (a->depth != best->depth) {

            return a->depth > best->depth;

        }

        return a->CommitID < best->CommitID;

    }

    // finds the deepest commit both heads come from or nullptr if there is none
    // aheadA gets the ids only a has and aheadB the ids only b has
    Commit* commonAncestor(Commit* a, Commit* b, RingQueue<int>& aheadA, RingQueue<int>& aheadB) {

        stampcount++; // a new search number so every old mark is stale

        RingQueue<int> visitedA;
        RingQueue<int> visitedB;

        stampAncestors(a, 'A', visitedA);
        stampAncestors(b, 'B', visitedB);

        Commit* best = nullptr;

        // ancestors of a are either shared or only in a
        for (int i = 0; i < visitedA.getSize(); i++) {

            Commit* temp = table[visitedA.get(i)];

            if (temp->stampB == stampcount) {

                if (betterLca(temp, best)) { best = temp; } // shared so it can be the answer

            }
            else {

                aheadA.push(temp->CommitID);

            }

        }

        // ancestors of b that a does not have
        for (int i = 0; i < visitedB.getSize(); i++) {

            Commit* temp = table[visitedB.get(i)];

            if (temp->stampA != stampcount) {

                aheadB.push(temp->CommitID);

            }

        }

        return best;

    }

    // only correct right after commonAncestor
    // true if c is an ancestor of the first head
    bool isAncestorOfA(Commit* c) {

        return c->stampA == stampcount;

    }

    // only correct right after commonAncestor
    // true if c is an ancestor of the second head
    bool isAncestorOfB(Commit* c) {

        return c->stampB == stampcount;

    }

};
