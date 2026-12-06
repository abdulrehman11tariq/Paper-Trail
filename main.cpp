// papertrail
// a terminal document explorer with version control for cs2001 data structures
//
// build   g++ -std=c++17 test.cpp -o papertrail
// run     ./papertrail   then type commands or use   run script.txt
//
// main creates every data structure
// each command is a function that gets only the structures it needs
// state holds the small things every command shares like the open document and the counters

#include <iostream>
#include <fstream>
#include <string>
#include <cstdint>
#include <cstdlib>
#include <new>
#include "HashMap.h"
#include "RingQueue.h"
#include "Stack.h"
#include "SAVL.h"
#include "N-aryTree.h"
#include "BloomFilter.h"
#include "CountingBloom.h"
#include "BPlusTree.h"
#include "MinHeap.h"
#include "linkGraph.h"
#include "CommitDAG.h"
using namespace std;

// allocation tracker of section 5.12
// operator new and delete are replaced so every allocation is counted
// these must be globals because operator new cannot take extra parameters
// each block has 16 extra bytes in front that say if it was made after main started
// so memory the runtime made before main is never reported as a leak

long long allocationsMade = 0;
long long allocationsFreed = 0;
bool trackingOn = false;

const size_t TRACK_HEADER = 16;

void* trackedAllocate(size_t size, bool canThrow) {
    unsigned char* raw = (unsigned char*)malloc(size + TRACK_HEADER);
    if (raw == nullptr) {
        if (canThrow) {
            throw bad_alloc();
        }
        return nullptr;
    }
    raw[0] = trackingOn ? 1 : 0;
    if (trackingOn) {
        allocationsMade++;
    }
    return raw + TRACK_HEADER;
}

void trackedFree(void* ptr) {
    if (ptr == nullptr) {
        return;
    }
    unsigned char* raw = (unsigned char*)ptr - TRACK_HEADER;
    if (raw[0] == 1) {
        allocationsFreed++;
    }
    free(raw);
}

void* operator new(size_t size) {
    return trackedAllocate(size, true);
}
void* operator new[](size_t size) {
    return trackedAllocate(size, true);
}
void* operator new(size_t size, const nothrow_t&) noexcept {
    return trackedAllocate(size, false);
}
void* operator new[](size_t size, const nothrow_t&) noexcept {
    return trackedAllocate(size, false);
}
void operator delete(void* ptr) noexcept {
    trackedFree(ptr);
}
void operator delete[](void* ptr) noexcept {
    trackedFree(ptr);
}
void operator delete(void* ptr, size_t) noexcept {
    trackedFree(ptr);
}
void operator delete[](void* ptr, size_t) noexcept {
    trackedFree(ptr);
}
void operator delete(void* ptr, const nothrow_t&) noexcept {
    trackedFree(ptr);
}
void operator delete[](void* ptr, const nothrow_t&) noexcept {
    trackedFree(ptr);
}

const int MAX_DOCUMENTS = 50;
const int MAX_LINES = 5000;
const int MAX_TEXT = 200;
const int BREADCRUMB_WIDTH = 40;
const int BPLUS_ORDER = 4;
const int MAX_PARTS = 16;

// string and number helpers written by hand
// whole number to text like 42 or -7
string numberText(long long n) {
    if (n == 0) {
        return "0";
    }
    bool negative = n < 0;
    if (negative) {
        n = -n;
    }
    string digits = "";
    while (n > 0) {
        digits = (char)('0' + n % 10) + digits;
        n = n / 10;
    }
    if (negative) {
        digits = "-" + digits;
    }
    return digits;
}

string trimText(string s) {
    int start = 0;
    int end = (int)s.length() - 1;
    while (start <= end && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r')) {
        start++;
    }
    while (end >= start && (s[end] == ' ' || s[end] == '\t' || s[end] == '\r')) {
        end--;
    }
    return s.substr(start, end - start + 1);
}

bool isLetterOrDigit(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

// at least one character and only letters and digits
bool isWordText(string s) {
    if (s.length() == 0) {
        return false;
    }
    for (int i = 0; i < (int)s.length(); i++) {
        if (!isLetterOrDigit(s[i])) {
            return false;
        }
    }
    return true;
}

bool isValidAuthor(string a) {
    return a.length() >= 1 && a.length() <= 16 && isWordText(a);
}

// reads a number made only of digits and gives false for anything else
bool readNumber(string s, int& out) {
    if (s.length() == 0 || s.length() > 9) {
        return false;
    }
    int n = 0;
    for (int i = 0; i < (int)s.length(); i++) {
        if (s[i] < '0' || s[i] > '9') {
            return false;
        }
        n = n * 10 + (s[i] - '0');
    }
    out = n;
    return true;
}

// 1 line or 3 lines
string plural(int n, string word) {
    if (n == 1) {
        return "1 " + word;
    }
    return numberText(n) + " " + word + "s";
}

string padRight(string s, int width) {
    while ((int)s.length() < width) {
        s += " ";
    }
    return s;
}

string lowerWord(string s) {
    for (int i = 0; i < (int)s.length(); i++) {
        if (s[i] >= 'A' && s[i] <= 'Z') {
            s[i] = (char)(s[i] - 'A' + 'a');
        }
    }
    return s;
}

// negative zero or positive like strcmp but upper and lower case count as the same
int compareNoCase(string a, string b) {
    string x = lowerWord(a);
    string y = lowerWord(b);
    if (x < y) {
        return -1;
    }
    if (x > y) {
        return 1;
    }
    return 0;
}

// every token of a text in order with repeats kept as section 2 says
void allTokens(string text, RingQueue<string>& out) {
    string current = "";
    for (int i = 0; i <= (int)text.length(); i++) {
        if (i < (int)text.length() && isLetterOrDigit(text[i])) {
            current += lowerWord(text.substr(i, 1));
        }
        else if (current != "") {
            out.push(current);
            current = "";
        }
    }
}

// e to the power x for x at most 0 using a series
// used by fptest instead of cmath
double expByHand(double x) {
    double y = -x;
    int halvings = 0;
    while (y > 0.5) {
        y = y / 2;
        halvings++;
    }
    double term = 1.0;
    double sum = 1.0;
    for (int i = 1; i < 30; i++) {
        term = term * y / i;
        sum += term;
    }
    for (int i = 0; i < halvings; i++) {
        sum = sum * sum;
    }
    return 1.0 / sum;
}

double powerByHand(double base, int times) {
    double result = 1.0;
    for (int i = 0; i < times; i++) {
        result = result * base;
    }
    return result;
}

// a fraction like 0.0082 as 0.82%
string percentText(double fraction) {
    long long hundredths = (long long)(fraction * 10000 + 0.5);
    string cents = numberText(hundredths % 100);
    if (cents.length() < 2) {
        cents = "0" + cents;
    }
    return numberText(hundredths / 100) + "." + cents + "%";
}


// splitting a command line
// parts gets every piece and quoted says which pieces were inside double quotes
// a backslash before a quote is a quote and any other backslash stays
// returns how many pieces there are and the bad quote flag is true when a quote is never closed

int splitLine(string line, string parts[], bool quoted[], bool& badQuote) {
    int count = 0;
    int pos = 0;
    badQuote = false;

    while (pos < (int)line.length()) {
        char c = line[pos];
        if (c == ' ' || c == '\t' || c == '\r') {
            pos++;
            continue;
        }

        string piece = "";
        bool isQuoted = (c == '"');

        if (isQuoted) {
            pos++;
            bool closed = false;
            while (pos < (int)line.length()) {
                if (line[pos] == '\\' && pos + 1 < (int)line.length() && line[pos + 1] == '"') {
                    piece += '"';
                    pos += 2;
                }
                else if (line[pos] == '"') {
                    pos++;
                    closed = true;
                    break;
                }
                else {
                    piece += line[pos];
                    pos++;
                }
            }
            if (!closed) {
                badQuote = true;
                return count;
            }
        }
        else {
            while (pos < (int)line.length() && line[pos] != ' ' && line[pos] != '\t' && line[pos] != '\r') {
                piece += line[pos];
                pos++;
            }
        }

        if (count < MAX_PARTS) {
            parts[count] = piece;
            quoted[count] = isQuoted;
        }
        count++;
    }
    return count;
}


// sorting written by hand
// insertion sort is stable so equal items keep their old order
// descending flips the comparison and never the list so ties still keep their order

void sortInts(int items[], int n) {
    for (int i = 1; i < n; i++) {
        int current = items[i];
        int j = i - 1;
        while (j >= 0 && current < items[j]) {
            items[j + 1] = items[j];
            j--;
        }
        items[j + 1] = current;
    }
}

void sortWords(string items[], int n) {
    for (int i = 1; i < n; i++) {
        string current = items[i];
        int j = i - 1;
        while (j >= 0 && current < items[j]) {
            items[j + 1] = items[j];
            j--;
        }
        items[j + 1] = current;
    }
}

void sortFoldersByName(TreeNode* items[], int n) {
    for (int i = 1; i < n; i++) {
        TreeNode* current = items[i];
        int j = i - 1;
        while (j >= 0 && compareNoCase(current->name, items[j]->name) < 0) {
            items[j + 1] = items[j];
            j--;
        }
        items[j + 1] = current;
    }
}


// the text of a document
// tree keeps the lines in order and lines maps a line id to its node
// every change goes through the functions below so the two always agree

struct LineText {
    SAVL tree;
    HashMap<SAVL_Node*> lines;
};

SAVL_Node* textFind(LineText& t, uint64_t id) {
    SAVL_Node** found = t.lines.find(id);
    if (found == nullptr) {
        return nullptr;
    }
    return *found;
}

SAVL_Node* textInsert(LineText& t, SAVL_Node* anchor, uint64_t id, string text, string author) {
    SAVL_Node* node = t.tree.insert(anchor, id, text, author);
    t.lines.insert(id, node);
    return node;
}

void textErase(LineText& t, SAVL_Node* node) {
    t.lines.remove(node->lineID);
    t.tree.erase(node);
}

void textEdit(LineText& t, SAVL_Node* node, string text, string author) {
    t.tree.edit(node, text, author);
}

int textCount(LineText& t) {
    return t.tree.count();
}

void textMapAll(LineText& t, SAVL_Node* node) {
    if (node == nullptr) {
        return;
    }
    t.lines.insert(node->lineID, node);
    textMapAll(t, node->left_child);
    textMapAll(t, node->right_child);
}

// dst becomes a copy of src with the same line ids
void textCopy(LineText& dst, LineText& src) {
    dst.tree = src.tree;
    dst.lines.clear();
    textMapAll(dst, dst.tree.Root);
}

// like the apply op of commitdag.h but it keeps the line id map in step
void applyOp(LineText& t, OP op) {
    if (op.type == 'I') {
        SAVL_Node* anchor = nullptr; // nullptr means the top
        if (op.anchorID != 0) {
            anchor = textFind(t, op.anchorID);
            if (anchor == nullptr) {
                anchor = t.tree.last();
            }
        }
        textInsert(t, anchor, op.LineId, op.newText, op.NewAuthor);
    }
    else if (op.type == 'D') {
        SAVL_Node* node = textFind(t, op.LineId);
        if (node != nullptr) {
            textErase(t, node);
        }
    }
    else {
        SAVL_Node* node = textFind(t, op.LineId);
        if (node != nullptr) {
            textEdit(t, node, op.newText, op.NewAuthor);
        }
    }
}


// one document
// text is the working text and staged holds the edits since the last save

struct Document {
    LineText text;
    RingQueue<OP> staged;
    Commit* head;

    Document() {
        head = nullptr;
    }
};


// the small things every command shares
// the data structures themselves are made in main and passed separately

struct State {
    TreeNode* currentFolder;
    TreeNode* currentDoc;

    int tick; // now() 
    int nextFileId;
    int nextBinNumber;
    uint64_t nextLineId;
    int lookupsAvoided;
    int highestCommit;

    bool checkOn;
    int checkedCommands;
    bool exitRequested;
    bool checkFailed;

    istream* answerSource; // where merge reads keep or take from
    bool answerEcho; // scripts print the answer after the prompt
    bool fuzzRunning;
    unsigned long long fuzzNumber;
    ofstream* fuzzFile;

    State(TreeNode* root) {
        currentFolder = root;
        currentDoc = nullptr;
        tick = 0;
        nextFileId = 1;
        nextBinNumber = 1;
        nextLineId = 1;
        lookupsAvoided = 0;
        highestCommit = 0;
        checkOn = false;
        checkedCommands = 0;
        exitRequested = false;
        checkFailed = false;
        answerSource = &cin;
        answerEcho = false;
        fuzzRunning = false;
        fuzzNumber = 0;
        fuzzFile = nullptr;
    }
};


// shared helpers

void usage(string syntax) {
    cout << "error: usage: " << syntax << endl;
}

bool inBin(NaryTree& tree, TreeNode* node) {
    TreeNode* cur = node;
    while (cur != nullptr) {
        if (cur == tree.getBin()) {
            return true;
        }
        cur = cur->parent;
    }
    return false;
}

// the file with this id even in the bin or nullptr
TreeNode* fileById(HashMap<TreeNode*>& filesById, int id) {
    TreeNode** found = filesById.find((uint64_t)id);
    if (found == nullptr) {
        return nullptr;
    }
    return *found;
}

// the file with this id only if it is not in the bin
TreeNode* liveFileById(NaryTree& tree, HashMap<TreeNode*>& filesById, int id) {
    TreeNode* file = fileById(filesById, id);
    if (file == nullptr || inBin(tree, file)) {
        return nullptr;
    }
    return file;
}

string folderPathOf(NaryTree& tree, TreeNode* file) {
    return tree.getPath(file->parent);
}

void collectFiles(TreeNode* node, RingQueue<TreeNode*>& out) {
    if (!node->isFolder) {
        out.push(node);
        return;
    }
    for (int i = 0; i < node->children.getCount(); i++) {
        collectFiles(node->children.get(i), out);
    }
}

// binned documents still count toward the limit of 50
int totalDocuments(NaryTree& tree) {
    return tree.countDocuments(tree.getRoot()) + tree.countDocuments(tree.getBin());
}

// line lengths plus one newline per line
int fileSize(TreeNode* file) {
    SAVL& t = file->doc->text.tree;
    int total = 0;
    for (int i = 1; i <= t.count(); i++) {
        total += (int)t.select(i)->line_text.length() + 1;
    }
    return total;
}

// a document in the folder we look from is printed by name and others by absolute path
// we look from the folder of the open document or else the current folder
TreeNode* referenceFolder(State& state) {
    if (state.currentDoc != nullptr) {
        return state.currentDoc->parent;
    }
    return state.currentFolder;
}

string shownName(NaryTree& tree, State& state, TreeNode* file) {
    if (file->parent == referenceFolder(state)) {
        return file->name;
    }
    return tree.getPath(file);
}

// the same rule for a path that may not exist any more
string shownPath(NaryTree& tree, State& state, string absPath) {
    int slash = -1;
    for (int i = 0; i < (int)absPath.length(); i++) {
        if (absPath[i] == '/') {
            slash = i;
        }
    }
    string folder = (slash <= 0) ? "/" : absPath.substr(0, slash);
    if (folder == tree.getPath(referenceFolder(state))) {
        return absPath.substr(slash + 1);
    }
    return absPath;
}

string shownNameById(NaryTree& tree, State& state, HashMap<TreeNode*>& filesById, int id) {
    TreeNode* file = fileById(filesById, id);
    if (file == nullptr) {
        return "F" + numberText(id);
    }
    return shownName(tree, state, file);
}

// the path table holds every live file and folder by absolute path
void addPathsToTable(NaryTree& tree, HashMap<TreeNode*>& pathTable, TreeNode* node) {
    pathTable.insert(tree.getPath(node), node);
    if (!node->isFolder) {
        return;
    }
    for (int i = 0; i < node->children.getCount(); i++) {
        addPathsToTable(tree, pathTable, node->children.get(i));
    }
}

void removePathsFromTable(NaryTree& tree, HashMap<TreeNode*>& pathTable, TreeNode* node) {
    pathTable.remove(tree.getPath(node));
    if (!node->isFolder) {
        return;
    }
    for (int i = 0; i < node->children.getCount(); i++) {
        removePathsFromTable(tree, pathTable, node->children.get(i));
    }
}

// resolves a path to a document and prints the error when it is not one
TreeNode* findDocument(NaryTree& tree, State& state, string path) {
    TreeNode* node = tree.resolvePath(state.currentFolder, path);
    if (node == nullptr) {
        cout << "error: " << path << " does not exist" << endl;
        return nullptr;
    }
    if (node->isFolder) {
        cout << "error: " << path << " is a folder, not a document" << endl;
        return nullptr;
    }
    return node;
}

bool needOpenDocument(State& state) {
    if (state.currentDoc == nullptr) {
        cout << "error: no document is open" << endl;
        return false;
    }
    return true;
}

bool refuseIfStaged(TreeNode* file) {
    if (file->doc->staged.getSize() > 0) {
        cout << "error: " << file->name << " has staged changes; save or discard first" << endl;
        return true;
    }
    return false;
}

// remembers the biggest commit id so the checker knows how far to look
Commit* trackCommit(State& state, Commit* c) {
    if (c->CommitID > state.highestCommit) {
        state.highestCommit = c->CommitID;
    }
    return c;
}

// the text at a commit
// the same walk as recover doc in commitdag.h but through the line id map
void recoverText(CommitDAG& dag, LineText& t, Commit* target) {
    MyStack chain(16);
    Commit* cur = target;
    while (cur != nullptr) {
        chain.push(cur->CommitID);
        cur = cur->parent1;
    }
    while (!chain.isEmpty()) {
        Commit* c = dag.getMyCommit(chain.peek());
        chain.pop();
        for (int i = 0; i < c->ops.getSize(); i++) {
            applyOp(t, c->ops.get(i));
        }
    }
}

// c12 gives 12 and anything else gives -1
int parseCommitName(string name) {
    if (name.length() < 2 || name.length() > 9 || name[0] != 'c') {
        return -1;
    }
    int n = 0;
    for (int i = 1; i < (int)name.length(); i++) {
        if (name[i] < '0' || name[i] > '9') {
            return -1;
        }
        n = n * 10 + (name[i] - '0');
    }
    return n;
}


// keeping the index and the graphs in step with the saved text                
// save merge fork rm restore and emptybin

// insert adds the line to every token of its text
// delete removes it from every token of the old text
// edit only touches tokens that are in one text and not the other
void indexOps(BPlusTree& index, int fileId, RingQueue<OP>& ops) {
    for (int i = 0; i < ops.getSize(); i++) {
        OP op = ops.get(i);
        if (op.type == 'I') {
            index.indexInsertLine(fileId, (long long)op.LineId, op.newText);
        }
        else if (op.type == 'D') {
            index.indexDeleteLine(fileId, (long long)op.LineId, op.oldText);
        }
        else {
            index.indexEditLine(fileId, (long long)op.LineId, op.oldText, op.newText);
        }
    }
}

// the file id a reference points at or -1 when no live document has that path
int resolveRef(HashMap<TreeNode*>& pathTable, string ref, string folderPath, string& absPath) {
    absPath = RefScanner::toAbsolute(ref, folderPath);
    TreeNode** found = pathTable.find(absPath);
    if (found == nullptr || (*found)->isFolder) {
        return -1;
    }
    return (*found)->fileID;
}

void refsOfText(string text, bool isEmbed, LGArray<string>& out) {
    if (isEmbed) {
        RefScanner::scanEmbeds(text, out);
    }
    else {
        RefScanner::scanLinks(text, out);
    }
}

// true if the graph holds this reference from src as an edge or as an unresolved path
bool graphHasRef(LinkGraph& g, int src, int dst, string absPath) {
    if (dst >= 0 && g.edgeCount(src, dst) > 0) {
        return true;
    }
    for (int i = 0; i < g.unresolvedCount(src); i++) {
        if (g.unresolvedPath(src, i) == absPath) {
            return true;
        }
    }
    return false;
}

// one change made to a graph so it can be undone
struct RefChange {
    int dst;
    string absPath;
    bool added;

    RefChange() {
        dst = -1;
        absPath = "";
        added = false;
    }
};

void undoRefChanges(LinkGraph& g, int src, RingQueue<RefChange>& done) {
    for (int i = done.getSize() - 1; i >= 0; i--) {
        RefChange c = done.get(i);
        if (c.added) {
            g.removeRef(src, c.dst, c.absPath);
        }
        else {
            g.addRef(src, c.dst, c.absPath);
        }
    }
}

// the cycle the graph found last as a.txt -> b.txt -> a.txt
string cycleText(LinkGraph& g, NaryTree& tree, State& state, HashMap<TreeNode*>& filesById) {
    string text = "";
    for (int i = 0; i < g.cyclePathSize(); i++) {
        if (i > 0) {
            text += " -> ";
        }
        text += shownNameById(tree, state, filesById, g.cyclePathAt(i));
    }
    return text;
}

// the references of the old text of each op go and those of the new text come in
// for embeds every new edge is checked for a cycle first
// on a cycle everything this call did is undone and it gives false
// the cycle is then in the graph and cycle text can print it
bool applyRefChanges(LinkGraph& g, bool isEmbed, int src, string folderPath, RingQueue<OP>& ops, HashMap<TreeNode*>& pathTable) {
    RingQueue<RefChange> done;

    for (int i = 0; i < ops.getSize(); i++) {
        OP op = ops.get(i);

        if (op.type == 'D' || op.type == 'E') {
            LGArray<string> oldRefs;
            refsOfText(op.oldText, isEmbed, oldRefs);
            for (int j = 0; j < oldRefs.size(); j++) {
                RefChange c;
                c.dst = resolveRef(pathTable, oldRefs.get(j), folderPath, c.absPath);
                if (!graphHasRef(g, src, c.dst, c.absPath)) {
                    continue;
                }
                g.removeRef(src, c.dst, c.absPath);
                done.push(c);
            }
        }

        if (op.type == 'I' || op.type == 'E') {
            LGArray<string> newRefs;
            refsOfText(op.newText, isEmbed, newRefs);
            for (int j = 0; j < newRefs.size(); j++) {
                RefChange c;
                c.dst = resolveRef(pathTable, newRefs.get(j), folderPath, c.absPath);
                if (isEmbed && c.dst >= 0 && g.wouldCreateCycle(src, c.dst)) {
                    undoRefChanges(g, src, done);
                    return false;
                }
                g.addRef(src, c.dst, c.absPath);
                c.added = true;
                done.push(c);
            }
        }
    }
    return true;
}

// adds every reference of a whole text without a cycle check for restore
void addAllRefs(LinkGraph& g, bool isEmbed, int src, string folderPath, LineText& text, HashMap<TreeNode*>& pathTable) {
    for (int i = 1; i <= textCount(text); i++) {
        LGArray<string> refs;
        refsOfText(text.tree.select(i)->line_text, isEmbed, refs);
        for (int j = 0; j < refs.size(); j++) {
            string absPath;
            int dst = resolveRef(pathTable, refs.get(j), folderPath, absPath);
            g.addRef(src, dst, absPath);
        }
    }
}


// folder and file commands of section 5.2

bool isGoodNewName(NaryTree& tree, string name) {
    if (name == "." || name == "..") {
        return false;
    }
    return tree.isValidName(name);
}

// root > university > notes.txt and root > ... > tail when longer than 40
string breadcrumb(NaryTree& tree, State& state) {
    RingQueue<string> upward;
    TreeNode* cur = state.currentFolder;
    while (cur != tree.getRoot()) {
        upward.push(cur->name);
        cur = cur->parent;
    }

    int folders = upward.getSize();
    int total = folders + 1 + (state.currentDoc != nullptr ? 1 : 0);
    string* seg = new string[total];
    seg[0] = "root";
    for (int i = 0; i < folders; i++) {
        seg[i + 1] = upward.get(folders - 1 - i);
    }
    if (state.currentDoc != nullptr) {
        seg[total - 1] = state.currentDoc->name;
    }

    string full = seg[0];
    for (int i = 1; i < total; i++) {
        full += " > " + seg[i];
    }

    string result = full;
    if ((int)full.length() > BREADCRUMB_WIDTH) {
        // the last segment always stays and earlier ones are added while they fit
        string tail = seg[total - 1];
        for (int i = total - 2; i >= 1; i--) {
            string longer = seg[i] + " > " + tail;
            if ((int)("root > ... > " + longer).length() > BREADCRUMB_WIDTH) {
                break;
            }
            tail = longer;
        }
        result = "root > ... > " + tail;
    }
    delete[] seg;
    seg = nullptr;
    return result;
}

void cmdPwd(NaryTree& tree, State& state) {
    cout << tree.getPath(state.currentFolder) << endl;
}

void cmdCd(NaryTree& tree, State& state, string path) {
    if (path == ".." && state.currentFolder == tree.getRoot()) {
        cout << "error: already at the root" << endl;
        return;
    }
    TreeNode* node = tree.resolvePath(state.currentFolder, path);
    if (node == nullptr) {
        cout << "error: " << path << " does not exist" << endl;
        return;
    }
    if (!node->isFolder) {
        cout << "error: " << path << " is not a folder" << endl;
        return;
    }
    state.currentFolder = node;
    state.currentDoc = nullptr; // cd closes the document without saving
}

void cmdMkdir(NaryTree& tree, HashMap<TreeNode*>& pathTable, State& state, string name) {
    if (!isGoodNewName(tree, name)) {
        cout << "error: invalid name \"" << name << "\"" << endl;
        return;
    }
    TreeNode* folder = tree.createFolder(state.currentFolder, name);
    if (folder == nullptr) {
        cout << "error: " << name << " already exists in " << tree.getPath(state.currentFolder) << endl;
        return;
    }
    pathTable.insert(tree.getPath(folder), folder);
}

// a new document node with an empty text in a folder
// used by new and fork
TreeNode* makeDocument(NaryTree& tree, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, LinkGraph& links, LinkGraph& embeds, State& state, TreeNode* folder, string name) {
    int id = state.nextFileId;
    state.nextFileId++;

    TreeNode* file = tree.createFile(folder, name, id, state.tick);
    file->doc = new Document();

    filesById.insert((uint64_t)id, file);
    pathTable.insert(tree.getPath(file), file);
    links.addVertex(id);
    embeds.addVertex(id);
    return file;
}

void cmdNew(NaryTree& tree, CommitDAG& dag, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, LinkGraph& links, LinkGraph& embeds, State& state, string name) {
    if (!isGoodNewName(tree, name)) {
        cout << "error: invalid name \"" << name << "\"" << endl;
        return;
    }
    if (tree.findChild(state.currentFolder, name) != nullptr) {
        cout << "error: " << name << " already exists in " << tree.getPath(state.currentFolder) << endl;
        return;
    }
    if (totalDocuments(tree) >= MAX_DOCUMENTS) {
        cout << "error: limit of 50 documents reached" << endl;
        return;
    }

    TreeNode* file = makeDocument(tree, pathTable, filesById, links, embeds, state, state.currentFolder, name);
    file->doc->head = trackCommit(state, dag.makeRoot(state.tick));

    // links that were waiting for this path now point here
    links.heal(tree.getPath(file), file->fileID);
    embeds.heal(tree.getPath(file), file->fileID);

    cout << "created " << name << " (F" << file->fileID << ")" << endl;
}

void cmdOpen(NaryTree& tree, State& state, string path) {
    TreeNode* file = findDocument(tree, state, path);
    if (file != nullptr) {
        state.currentDoc = file;
    }
}

void cmdStar(NaryTree& tree, State& state, string path, bool on) {
    TreeNode* node = tree.resolvePath(state.currentFolder, path);
    if (node == nullptr) {
        cout << "error: " << path << " does not exist" << endl;
        return;
    }
    if (node->isFolder) {
        cout << "error: only files can be starred" << endl;
        return;
    }
    if (on && node->starred) {
        cout << "error: " << node->name << " is already starred" << endl;
        return;
    }
    if (!on && !node->starred) {
        cout << "error: " << node->name << " is not starred" << endl;
        return;
    }
    node->starred = on;
}

void cmdProps(NaryTree& tree, State& state, string path) {
    TreeNode* node = tree.resolvePath(state.currentFolder, path);
    if (node == nullptr) {
        cout << "error: " << path << " does not exist" << endl;
        return;
    }
    if (node->isFolder) {
        cout << "error: only files have properties" << endl;
        return;
    }

    string ext = tree.getExtension(node);
    if (ext == "") {
        ext = "none";
    }

    cout << "name: " << node->name << endl;
    cout << "extension: " << ext << endl;
    cout << "lines: " << textCount(node->doc->text) << endl;
    cout << "size: " << fileSize(node) << " bytes" << endl;
    cout << "last modified: t=" << node->lastModified << endl;
    cout << "starred: " << (node->starred ? "yes" : "no") << endl;
}

// compares two files on the ls key
// 0 name 1 modified 2 size 3 extension
int lsCompare(NaryTree& tree, TreeNode* a, TreeNode* b, int key) {
    if (key == 0) {
        return compareNoCase(a->name, b->name);
    }
    if (key == 1) {
        return a->lastModified - b->lastModified;
    }
    if (key == 2) {
        return fileSize(a) - fileSize(b);
    }
    return compareNoCase(tree.getExtension(a), tree.getExtension(b));
}

// stable insertion sort of files on the ls key
void sortFilesForLs(NaryTree& tree, TreeNode* items[], int n, int key, bool descending) {
    for (int i = 1; i < n; i++) {
        TreeNode* current = items[i];
        int j = i - 1;
        while (j >= 0) {
            int c = lsCompare(tree, current, items[j], key);
            bool goesFirst = descending ? (c > 0) : (c < 0);
            if (!goesFirst) {
                break;
            }
            items[j + 1] = items[j];
            j--;
        }
        items[j + 1] = current;
    }
}

void printLsRow(TreeNode* item) {
    if (item->isFolder) {
        cout << "  " << item->name << "/" << endl;
        return;
    }
    string size = numberText(fileSize(item)) + " B";
    while (size.length() < 7) {
        size = " " + size;
    }
    cout << (item->starred ? "* " : "  ")
        << padRight(item->name, 16) << " "
        << padRight(plural(textCount(item->doc->text), "line"), 12)
        << size << "  t=" << item->lastModified << endl;
}

// starred files first then folders a to z then the other files
void cmdLs(NaryTree& tree, State& state, int key, bool descending) {
    TreeNode* folder = state.currentFolder;
    int count = folder->children.getCount();

    TreeNode** starred = new TreeNode * [count + 1];
    TreeNode** folders = new TreeNode * [count + 1];
    TreeNode** others = new TreeNode * [count + 1];
    int s = 0;
    int f = 0;
    int o = 0;

    for (int i = 0; i < count; i++) {
        TreeNode* item = folder->children.get(i);
        if (item->isFolder) {
            folders[f++] = item;
        }
        else if (item->starred) {
            starred[s++] = item;
        }
        else {
            others[o++] = item;
        }
    }

    sortFilesForLs(tree, starred, s, key, descending);
    sortFoldersByName(folders, f);
    sortFilesForLs(tree, others, o, key, descending);

    for (int i = 0; i < s; i++) {
        printLsRow(starred[i]);
    }
    for (int i = 0; i < f; i++) {
        printLsRow(folders[i]);
    }
    for (int i = 0; i < o; i++) {
        printLsRow(others[i]);
    }

    delete[] starred;
    starred = nullptr;
    delete[] folders;
    folders = nullptr;
    delete[] others;
    others = nullptr;
}

// moves a file or folder to the bin
// its documents leave both graphs and the path table
void cmdRm(NaryTree& tree, HashMap<TreeNode*>& pathTable, LinkGraph& links, LinkGraph& embeds, State& state, string path) {
    TreeNode* node = tree.resolvePath(state.currentFolder, path);
    if (node == nullptr) {
        cout << "error: " << path << " does not exist" << endl;
        return;
    }
    if (node == tree.getRoot()) {
        cout << "error: the root cannot be removed" << endl;
        return;
    }

    // a binned document must equal its saved text so staged edits block rm
    RingQueue<TreeNode*> files;
    collectFiles(node, files);
    for (int i = 0; i < files.getSize(); i++) {
        if (refuseIfStaged(files.get(i))) {
            return;
        }
    }

    for (int i = 0; i < files.getSize(); i++) {
        TreeNode* file = files.get(i);
        links.removeVertex(file->fileID, tree.getPath(file));
        embeds.removeVertex(file->fileID, tree.getPath(file));
    }
    removePathsFromTable(tree, pathTable, node);

    // close what is being removed
    for (TreeNode* cur = state.currentDoc; cur != nullptr; cur = cur->parent) {
        if (cur == node) {
            state.currentDoc = nullptr;
            break;
        }
    }
    for (TreeNode* cur = state.currentFolder; cur != nullptr; cur = cur->parent) {
        if (cur == node) {
            state.currentFolder = tree.getRoot();
            break;
        }
    }

    int number = state.nextBinNumber;
    state.nextBinNumber++;
    tree.moveToBin(node, number);

    cout << "moved " << node->name << (node->isFolder ? "/" : "")
        << " to the recycle bin as item " << number << endl;
}

void cmdBin(NaryTree& tree) {
    TreeNode* bin = tree.getBin();
    if (bin->children.getCount() == 0) {
        cout << "the bin is empty" << endl;
        return;
    }
    for (int i = 0; i < bin->children.getCount(); i++) {
        TreeNode* item = bin->children.get(i);
        cout << item->binNumber << " " << item->name;
        if (item->isFolder) {
            cout << "/ from " << item->originalParentPath
                << " (" << plural(tree.countDocuments(item), "document") << ")" << endl;
        }
        else {
            cout << " from " << item->originalParentPath << endl;
        }
    }
}

// puts an item back and gives its documents their graph edges again
// it is undone if it would close an embed cycle
void cmdRestore(NaryTree& tree, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, LinkGraph& links, LinkGraph& embeds, State& state, int number) {
    TreeNode* item = tree.findmyBin(number);
    if (item == nullptr) {
        cout << "error: the bin has no item " << number << endl;
        return;
    }

    string oldFolder = item->originalParentPath;
    string oldName = item->originalName;

    tree.restore(item);
    addPathsToTable(tree, pathTable, item);

    // vertices first so documents restored together find each other
    RingQueue<TreeNode*> files;
    collectFiles(item, files);
    for (int i = 0; i < files.getSize(); i++) {
        links.addVertex(files.get(i)->fileID);
        embeds.addVertex(files.get(i)->fileID);
    }
    for (int i = 0; i < files.getSize(); i++) {
        TreeNode* file = files.get(i);
        addAllRefs(links, false, file->fileID, folderPathOf(tree, file), file->doc->text, pathTable);
        addAllRefs(embeds, true, file->fileID, folderPathOf(tree, file), file->doc->text, pathTable);
    }
    for (int i = 0; i < files.getSize(); i++) {
        TreeNode* file = files.get(i);
        links.heal(tree.getPath(file), file->fileID);
        embeds.heal(tree.getPath(file), file->fileID);
    }

    // a new cycle must use an embed of a restored document
    string cycle = "";
    for (int i = 0; i < files.getSize() && cycle == ""; i++) {
        int me = files.get(i)->fileID;
        for (int j = 0; j < embeds.outCount(me) && cycle == ""; j++) {
            if (embeds.wouldCreateCycle(me, embeds.outAt(me, j))) {
                cycle = cycleText(embeds, tree, state, filesById);
            }
        }
    }
    if (cycle != "") {
        for (int i = 0; i < files.getSize(); i++) {
            links.removeVertex(files.get(i)->fileID, tree.getPath(files.get(i)));
            embeds.removeVertex(files.get(i)->fileID, tree.getPath(files.get(i)));
        }
        removePathsFromTable(tree, pathTable, item);
        tree.moveToBin(item, number);
        item->name = oldName;
        item->originalName = oldName;
        item->originalParentPath = oldFolder;
        cout << "error: restore rejected, it would create an embed cycle" << endl;
        cout << "  " << cycle << endl;
        return;
    }

    bool folderChanged = tree.getPath(item->parent) != oldFolder;
    bool nameChanged = item->name != oldName;

    cout << "restored " << tree.getPath(item);
    if (folderChanged && nameChanged) {
        cout << " (its folder is not available; " << oldName << " was taken)";
    }
    else if (folderChanged) {
        cout << " (its folder " << oldFolder << " is not available)";
    }
    else if (nameChanged) {
        cout << " (" << oldName << " was taken)";
    }
    cout << endl;
}

// deletes everything in the bin for good
// each document loses its postings and lets go of its commits before the tree frees the nodes
void cmdEmptyBin(NaryTree& tree, CommitDAG& dag, BPlusTree& index, HashMap<TreeNode*>& filesById) {
    TreeNode* bin = tree.getBin();
    int items = bin->children.getCount();

    RingQueue<TreeNode*> files;
    collectFiles(bin, files);
    for (int i = 0; i < files.getSize(); i++) {
        TreeNode* file = files.get(i);
        index.purgeFile(file->fileID);
        dag.releaseHead(file->doc->head);
        filesById.remove((uint64_t)file->fileID);
        delete file->doc;
        file->doc = nullptr;
    }

    int docs = tree.emptyBin();
    cout << "emptied the bin: " << plural(items, "item") << " deleted permanently, "
        << plural(docs, "document") << " freed" << endl;
}


// the blocklist check of section 5.11
// the counting filter answers first and when it says no the exact set is never asked
// the count flag says if such a skipped lookup goes into the avoided counter

bool isBlockedToken(CountingBloom& blockFilter, HashMap<bool>& blockedWords, State& state, string token, bool countIt) {
    if (!blockFilter.mightContain(token)) {
        if (countIt) {
            state.lookupsAvoided++;
        }
        return false;
    }
    return blockedWords.contains(token);
}

// one warning for every blocked word of a line
// with nothing blocked there is nothing to check so nothing is counted
void warnBlocked(CountingBloom& blockFilter, HashMap<bool>& blockedWords, State& state, string text, int lineNumber) {
    if (blockedWords.size() == 0) {
        return;
    }
    StringList words;
    getDistinctTokens(text, words);
    for (int i = 0; i < words.size; i++) {
        if (isBlockedToken(blockFilter, blockedWords, state, words.items[i], true)) {
            cout << "warning: line " << lineNumber << " contains blocked word \"" << words.items[i] << "\"" << endl;
        }
    }
}

// used by the status line so it does not touch the avoided counter
bool lineHasBlocked(CountingBloom& blockFilter, HashMap<bool>& blockedWords, State& state, string text) {
    StringList words;
    getDistinctTokens(text, words);
    for (int i = 0; i < words.size; i++) {
        if (isBlockedToken(blockFilter, blockedWords, state, words.items[i], false)) {
            return true;
        }
    }
    return false;
}


// the editing commands of section 5.3
// every edit makes an op then applies it to the working text and stages it

bool textIsShortEnough(string text) {
    if ((int)text.length() > MAX_TEXT) {
        cout << "error: line text is longer than 200 characters" << endl;
        return false;
    }
    return true;
}

bool roomForOneLine(State& state) {
    if (textCount(state.currentDoc->doc->text) >= MAX_LINES) {
        cout << "error: limit of 5000 lines per document reached" << endl;
        return false;
    }
    return true;
}

bool lineExists(int number, int lines) {
    if (number < 1 || number > lines) {
        cout << "error: line " << number << " does not exist (the document has "
            << plural(lines, "line") << ")" << endl;
        return false;
    }
    return true;
}

// applies an op to the open document and stages it
void stageOp(State& state, OP op) {
    Document* doc = state.currentDoc->doc;
    applyOp(doc->text, op);
    doc->staged.push(op);

    string kind = "InsertLine";
    if (op.type == 'D') {
        kind = "DeleteLine";
    }
    if (op.type == 'E') {
        kind = "EditLine";
    }
    cout << "staged " << kind << "(L" << op.LineId << ")" << endl;
}

// the anchor is the line the new one goes after and 0 means the top
void stageNewLine(CountingBloom& blockFilter, HashMap<bool>& blockedWords, State& state, uint64_t anchorId, string text, string author, int lineNumber) {
    OP op = makeInsert(state.nextLineId, anchorId, text, author);
    state.nextLineId++;
    stageOp(state, op);
    warnBlocked(blockFilter, blockedWords, state, text, lineNumber);
}

uint64_t lastLineId(LineText& t) {
    if (t.tree.last() == nullptr) {
        return 0;
    }
    return t.tree.last()->lineID;
}

void asAdd(CountingBloom& blockFilter, HashMap<bool>& blockedWords, State& state, string author, string text) {
    if (!textIsShortEnough(text)) {
        return;
    }
    if (!roomForOneLine(state)) {
        return;
    }
    LineText& t = state.currentDoc->doc->text;
    stageNewLine(blockFilter, blockedWords, state, lastLineId(t), text, author, textCount(t) + 1);
}

void asInsert(CountingBloom& blockFilter, HashMap<bool>& blockedWords, State& state, string author, int number, string text) {
    if (!textIsShortEnough(text)) {
        return;
    }

    LineText& t = state.currentDoc->doc->text;
    int lines = textCount(t);
    if (number < 1 || number > lines + 1) {
        cout << "error: cannot insert at line " << number << " (the document has " << plural(lines, "line")
            << "; use 1 to " << lines + 1 << ")" << endl;
        return;
    }
    if (!roomForOneLine(state)) {
        return;
    }

    uint64_t anchor = 0;
    if (number > 1) {
        anchor = t.tree.select(number - 1)->lineID;
    }
    stageNewLine(blockFilter, blockedWords, state, anchor, text, author, number);
}

void asEdit(CountingBloom& blockFilter, HashMap<bool>& blockedWords, State& state, string author, int number, string text) {
    if (!textIsShortEnough(text)) {
        return;
    }

    LineText& t = state.currentDoc->doc->text;
    if (!lineExists(number, textCount(t))) {
        return;
    }

    // the old text and author go in the op so it can be undone
    SAVL_Node* node = t.tree.select(number);
    stageOp(state, makeEdit(node->lineID, node->line_text, text, node->author, author));
    warnBlocked(blockFilter, blockedWords, state, text, number);
}

void asDelete(State& state, int number) {
    LineText& t = state.currentDoc->doc->text;
    if (!lineExists(number, textCount(t))) {
        return;
    }

    // the line above goes in the op so discard can put the line back in its place
    SAVL_Node* node = t.tree.select(number);
    SAVL_Node* above = t.tree.predecessor(node);
    uint64_t aboveId = 0;
    if (above != nullptr) {
        aboveId = above->lineID;
    }

    stageOp(state, makeDelete(node->lineID, aboveId, node->line_text, node->author));
}

// a dry run first checks that the embed would not make a cycle
void asEmbed(NaryTree& tree, LinkGraph& embeds, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, CountingBloom& blockFilter, HashMap<bool>& blockedWords, State& state, string author, string name) {
    if (!RefScanner::validRef(name)) {
        cout << "error: invalid name \"" << name << "\"" << endl;
        return;
    }
    if (!roomForOneLine(state)) {
        return;
    }

    int me = state.currentDoc->fileID;
    string absPath;
    int target = resolveRef(pathTable, name, folderPathOf(tree, state.currentDoc), absPath);

    if (target >= 0 && embeds.wouldCreateCycle(me, target)) {
        cout << "error: embed rejected, it would create a cycle" << endl;
        cout << "  " << cycleText(embeds, tree, state, filesById) << endl;
        return;
    }

    LineText& t = state.currentDoc->doc->text;
    stageNewLine(blockFilter, blockedWords, state, lastLineId(t), "{{embed:" + name + "}}", author, textCount(t) + 1);
}


// show and authors

// prints the documents embedded in one line below it
// level 1 is indented 4 spaces and each deeper level 4 more
// open holds the ids being expanded so a cycle prints a note instead
void printEmbeds(NaryTree& tree, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, TreeNode* holder, string lineText, int level, int open[], int openCount) {
    LGArray<string> refs;
    RefScanner::scanEmbeds(lineText, refs);

    for (int r = 0; r < refs.size(); r++) {
        string absPath;
        int id = resolveRef(pathTable, refs.get(r), folderPathOf(tree, holder), absPath);
        if (id < 0) {
            continue;
        }

        string indent = "";
        for (int i = 0; i < level * 4; i++) {
            indent += " ";
        }

        bool alreadyOpen = false;
        for (int i = 0; i < openCount; i++) {
            if (open[i] == id) {
                alreadyOpen = true;
            }
        }
        if (alreadyOpen) {
            cout << indent << "[embed cycle skipped]" << endl;
            continue;
        }
        if (level > 8) {
            continue;
        }

        TreeNode* inner = liveFileById(tree, filesById, id);
        SAVL& t = inner->doc->text.tree;
        open[openCount] = id;
        for (int i = 1; i <= t.count(); i++) {
            SAVL_Node* node = t.select(i);
            cout << indent << "[" << node->author << "] " << node->line_text << endl;
            printEmbeds(tree, pathTable, filesById, inner, node->line_text, level + 1, open, openCount + 1);
        }
    }
}

void printStatusLine(LinkGraph& links, CountingBloom& blockFilter, HashMap<bool>& blockedWords, State& state, TreeNode* file) {
    Document* doc = file->doc;
    int id = file->fileID;

    int blocked = 0;
    for (int i = 1; i <= textCount(doc->text); i++) {
        if (lineHasBlocked(blockFilter, blockedWords, state, doc->text.tree.select(i)->line_text)) {
            blocked++;
        }
    }

    cout << file->name
        << " | head c" << doc->head->CommitID
        << " | " << plural(textCount(doc->text), "line")
        << " | staged " << doc->staged.getSize()
        << " | links out " << (links.outCount(id) + links.unresolvedCount(id))
        << " | backlinks " << links.inCount(id)
        << " | blocked " << blocked << endl;
}

void cmdShow(NaryTree& tree, LinkGraph& links, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, CountingBloom& blockFilter, HashMap<bool>& blockedWords, State& state) {
    if (!needOpenDocument(state)) {
        return;
    }

    SAVL& t = state.currentDoc->doc->text.tree;
    int open[16];
    open[0] = state.currentDoc->fileID;

    for (int i = 1; i <= t.count(); i++) {
        SAVL_Node* node = t.select(i);
        cout << i << " [" << node->author << "] " << node->line_text << endl;
        printEmbeds(tree, pathTable, filesById, state.currentDoc, node->line_text, 1, open, 1);
    }
    printStatusLine(links, blockFilter, blockedWords, state, state.currentDoc);
}

// lines per author in order of first appearance
void cmdAuthors(State& state) {
    if (!needOpenDocument(state)) {
        return;
    }

    SAVL& t = state.currentDoc->doc->text.tree;
    int lines = t.count();
    if (lines == 0) {
        return;
    }

    string* names = new string[lines];
    int* counts = new int[lines];
    int used = 0;

    for (int i = 1; i <= lines; i++) {
        string a = t.select(i)->author;
        int found = -1;
        for (int j = 0; j < used; j++) {
            if (names[j] == a) {
                found = j;
            }
        }
        if (found == -1) {
            names[used] = a;
            counts[used] = 1;
            used++;
        }
        else {
            counts[found]++;
        }
    }

    for (int i = 0; i < used; i++) {
        cout << names[i] << " " << plural(counts[i], "line") << endl;
    }

    delete[] names;
    names = nullptr;
    delete[] counts;
    counts = nullptr;
}


// the version control commands

// the embed check runs first because a cycle must reject the whole save
// after the commit the index and the link graph follow the newly saved text
void cmdSave(NaryTree& tree, CommitDAG& dag, BPlusTree& index, LinkGraph& links, LinkGraph& embeds, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, State& state) {
    if (!needOpenDocument(state)) {
        return;
    }

    TreeNode* file = state.currentDoc;
    Document* doc = file->doc;
    if (doc->staged.getSize() == 0) {
        cout << "nothing to save" << endl;
        return;
    }

    int id = file->fileID;
    string folder = folderPathOf(tree, file);

    if (!applyRefChanges(embeds, true, id, folder, doc->staged, pathTable)) {
        cout << "error: save rejected, it would create an embed cycle" << endl;
        cout << "  " << cycleText(embeds, tree, state, filesById) << endl;
        return;
    }

    int opCount = doc->staged.getSize();
    doc->head = trackCommit(state, dag.save(doc->head, doc->staged, state.tick));

    indexOps(index, id, doc->staged);
    applyRefChanges(links, false, id, folder, doc->staged, pathTable);

    doc->staged.clear();
    file->lastModified = state.tick;
    cout << "saved c" << doc->head->CommitID << " (" << plural(opCount, "op") << ")" << endl;
}

// every staged op is undone newest first with its inverse
void cmdDiscard(State& state) {
    if (!needOpenDocument(state)) {
        return;
    }

    Document* doc = state.currentDoc->doc;
    int count = doc->staged.getSize();
    if (count == 0) {
        cout << "nothing to discard" << endl;
        return;
    }

    for (int i = count - 1; i >= 0; i--) {
        applyOp(doc->text, inverseOf(doc->staged.get(i)));
    }
    doc->staged.clear();
    cout << "discarded " << plural(count, "staged op") << endl;
}

// the authors of a commit in order of first appearance
// a delete records no new author so it adds nobody
string commitAuthors(Commit* c) {
    RingQueue<string> seen;
    string text = "";
    for (int i = 0; i < c->ops.getSize(); i++) {
        string a = c->ops.get(i).NewAuthor;
        if (a == "") {
            continue;
        }

        bool already = false;
        for (int j = 0; j < seen.getSize(); j++) {
            if (seen.get(j) == a) {
                already = true;
            }
        }
        if (already) {
            continue;
        }

        seen.push(a);
        if (text != "") {
            text += ", ";
        }
        text += a;
    }
    return text;
}

// the first parent chain from the head down to the root
void cmdLog(State& state) {
    if (!needOpenDocument(state)) {
        return;
    }

    Commit* c = state.currentDoc->doc->head;
    while (c != nullptr) {
        cout << "c" << c->CommitID << " t=" << c->tick << " depth " << c->depth;
        if (c->parent1 == nullptr) {
            cout << " root" << endl;
        }
        else {
            cout << " ops " << c->ops.getSize();
            if (c->parent2 != nullptr) {
                cout << " merges c" << c->parent2->CommitID;
            }
            string authors = commitAuthors(c);
            if (authors != "") {
                cout << " authors " << authors;
            }
            cout << endl;
        }
        c = c->parent1;
    }
}

void cmdView(CommitDAG& dag, State& state, string name) {
    if (!needOpenDocument(state)) {
        return;
    }

    int id = parseCommitName(name);
    if (id < 0) {
        usage("view <commit>");
        return;
    }

    Commit* target = dag.getMyCommit(id);
    Commit* head = state.currentDoc->doc->head;
    if (target == nullptr || !dag.isCommitChain(head, target)) {
        cout << "error: " << name << " is not in the first-parent history of " << state.currentDoc->name << endl;
        return;
    }

    LineText old;
    recoverText(dag, old, target);

    cout << "view " << name << " (read-only, " << plural(textCount(old), "line") << ")" << endl;
    for (int i = 1; i <= textCount(old); i++) {
        SAVL_Node* node = old.tree.select(i);
        cout << i << " [" << node->author << "] " << node->line_text << endl;
    }
}

// a fork can close an embed cycle in two ways
// the copy embeds everything the source embeds
// and documents waiting for the new path start embedding the copy
// this is a dry run so a refused fork changes nothing
bool forkMakesEmbedCycle(NaryTree& tree, LinkGraph& embeds, HashMap<TreeNode*>& filesById, State& state, TreeNode* source, string newName, string newPath, string& cycle) {
    int src = source->fileID;

    for (int i = 0; i < embeds.unresolvedCount(src); i++) {
        if (embeds.unresolvedPath(src, i) == newPath) {
            cycle = newName + " -> " + newName;
            return true;
        }
    }

    RingQueue<int> waiting;
    for (int id = 1; id < state.nextFileId; id++) {
        if (liveFileById(tree, filesById, id) == nullptr) {
            continue;
        }
        for (int i = 0; i < embeds.unresolvedCount(id); i++) {
            if (embeds.unresolvedPath(id, i) == newPath) {
                waiting.push(id);
                break;
            }
        }
    }

    for (int t = 0; t < embeds.outCount(src); t++) {
        int target = embeds.outAt(src, t);
        for (int w = 0; w < waiting.getSize(); w++) {
            if (embeds.wouldCreateCycle(waiting.get(w), target)) {
                // the graph gives target ... waiting target so the last one is dropped
                cycle = newName;
                for (int i = 0; i + 1 < embeds.cyclePathSize(); i++) {
                    cycle += " -> " + shownNameById(tree, state, filesById, embeds.cyclePathAt(i));
                }
                cycle += " -> " + newName;
                return true;
            }
        }
    }
    return false;
}

// the copy has the same lines and shares the head commit of the source
void cmdFork(NaryTree& tree, CommitDAG& dag, BPlusTree& index, LinkGraph& links, LinkGraph& embeds, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, State& state, string sourcePath, string name) {
    TreeNode* source = findDocument(tree, state, sourcePath);
    if (source == nullptr) {
        return;
    }
    if (refuseIfStaged(source)) {
        return;
    }

    TreeNode* folder = source->parent;
    if (!isGoodNewName(tree, name)) {
        cout << "error: invalid name \"" << name << "\"" << endl;
        return;
    }
    if (tree.findChild(folder, name) != nullptr) {
        cout << "error: " << name << " already exists in " << tree.getPath(folder) << endl;
        return;
    }
    if (totalDocuments(tree) >= MAX_DOCUMENTS) {
        cout << "error: limit of 50 documents reached" << endl;
        return;
    }

    string newPath = tree.getPath(folder);
    if (newPath == "/") {
        newPath = "/" + name;
    }
    else {
        newPath = newPath + "/" + name;
    }

    string cycle;
    if (forkMakesEmbedCycle(tree, embeds, filesById, state, source, name, newPath, cycle)) {
        cout << "error: fork rejected, it would create an embed cycle" << endl;
        cout << "  " << cycle << endl;
        return;
    }

    TreeNode* copy = makeDocument(tree, pathTable, filesById, links, embeds, state, folder, name);
    textCopy(copy->doc->text, source->doc->text);
    copy->doc->head = source->doc->head;
    dag.addHead(copy->doc->head);

    index.copyFile(source->fileID, copy->fileID);
    links.forkVertex(source->fileID, copy->fileID);
    embeds.forkVertex(source->fileID, copy->fileID);
    links.heal(newPath, copy->fileID);
    embeds.heal(newPath, copy->fileID);

    cout << "created " << name << " (F" << copy->fileID << ") as a fork of "
        << source->name << " at c" << copy->doc->head->CommitID << endl;
}

void printAhead(string name, RingQueue<int>& ahead) {
    int count = ahead.getSize();
    cout << name << " is " << plural(count, "commit") << " ahead";
    if (count > 0) {
        int* ids = new int[count];
        for (int i = 0; i < count; i++) {
            ids[i] = ahead.get(i);
        }
        sortInts(ids, count);

        cout << " (";
        for (int i = 0; i < count; i++) {
            if (i > 0) {
                cout << ", ";
            }
            cout << "c" << ids[i];
        }
        cout << ")";
        delete[] ids;
        ids = nullptr;
    }
    cout << endl;
}

void cmdCommon(NaryTree& tree, CommitDAG& dag, State& state, string firstPath, string secondPath) {
    TreeNode* first = findDocument(tree, state, firstPath);
    if (first == nullptr) {
        return;
    }
    TreeNode* second = findDocument(tree, state, secondPath);
    if (second == nullptr) {
        return;
    }

    RingQueue<int> aheadFirst;
    RingQueue<int> aheadSecond;
    Commit* lca = dag.commonAncestor(first->doc->head, second->doc->head, aheadFirst, aheadSecond);

    if (lca == nullptr) {
        cout << "error: " << first->name << " and " << second->name << " share no common ancestor" << endl;
        return;
    }

    cout << "common ancestor: c" << lca->CommitID << " (depth " << lca->depth << ")" << endl;
    printAhead(first->name, aheadFirst);
    printAhead(second->name, aheadSecond);
}


// the random numbers of the fuzzer of section 5.12
// state = (state * 1103515245 + 12345) mod 2^31
// they are here because merge also asks the fuzzer for keep or take

int fuzzNext(State& state) {
    state.fuzzNumber = (state.fuzzNumber * 1103515245ULL + 12345ULL) % 2147483648ULL;
    return (int)state.fuzzNumber;
}

// a number from 0 to n minus 1
int fuzzPick(State& state, int n) {
    if (n <= 0) {
        return 0;
    }
    return fuzzNext(state) % n;
}

// a merge answer made by the generator
// it is written to the fuzz file right after the merge so a replay reads the same answer
string nextFuzzAnswer(State& state) {
    string answer = "take";
    if (fuzzPick(state, 2) == 0) {
        answer = "keep";
    }
    *state.fuzzFile << answer << "\n";
    return answer;
}


// merge incoming into current of section 5.6
// the ops of the incoming branch since the common ancestor are replayed
// on a copy of the target text using the table of section 5.6
// only when everything worked the copy replaces the target text

// prints the prompt and reads one answer
// gives false when the input ended so the merge is aborted
bool readAnswer(State& state, string prompt, string& answer) {
    cout << prompt;

    if (state.fuzzRunning) {
        answer = nextFuzzAnswer(state);
        cout << answer << endl;
        return true;
    }

    string line;
    while (getline(*state.answerSource, line)) {
        line = trimText(line);
        // a script skips blank lines and comments here too
        if (state.answerEcho && (line == "" || line[0] == '#')) {
            continue;
        }
        if (state.answerEcho) {
            cout << line << endl;
        }
        answer = line;
        return true;
    }
    cout << endl;
    return false;
}

// what the target did to a line since the common ancestor
struct Touch {
    bool edited;
    bool deleted;
    uint64_t prevId; // the line above when the target deleted it

    Touch() {
        edited = false;
        deleted = false;
        prevId = 0;
    }
};

// everything one merge needs while it runs
// the blocklist parts are here because inserts and edits warn about blocked words
struct MergeState {
    LineText work; // copy of the target text
    HashMap<Touch> touched; // lines the target edited or deleted
    HashMap<char> answers; // keep or take already chosen for a line
    RingQueue<OP> applied; // ops really applied for the merge commit
    int nApplied;
    int nSkipped;
    int nKept;
    int nNoted;
    bool aborted;

    CountingBloom& blockFilter;
    HashMap<bool>& blockedWords;
    State& state;

    MergeState(CountingBloom& filter, HashMap<bool>& words, State& s)
        : blockFilter(filter), blockedWords(words), state(s) {
        nApplied = 0;
        nSkipped = 0;
        nKept = 0;
        nNoted = 0;
        aborted = false;
    }
};

bool findTouch(MergeState& ms, uint64_t lineId, Touch& out) {
    Touch* found = ms.touched.find(lineId);
    if (found == nullptr) {
        return false;
    }
    out = *found;
    return true;
}

string quoted(string text) {
    return "\"" + text + "\"";
}

// asks keep or take or abort for one line and gives its first letter in capitals
// an answer given earlier for the same line is used again
char decide(MergeState& ms, uint64_t lineId, string kind, string current, string incoming) {
    char* remembered = ms.answers.find(lineId);
    if (remembered != nullptr) {
        return *remembered;
    }

    cout << "conflict on L" << lineId << " (" << kind << ")" << endl;
    cout << "  current : " << current << endl;
    cout << "  incoming: " << incoming << endl;

    string prompt = "choose keep or take (or abort): ";
    while (true) {
        string answer;
        if (!readAnswer(ms.state, prompt, answer)) {
            ms.aborted = true;
            return 'A';
        }
        if (answer == "keep") {
            ms.answers.insert(lineId, 'K');
            return 'K';
        }
        if (answer == "take") {
            ms.answers.insert(lineId, 'T');
            return 'T';
        }
        if (answer == "abort") {
            ms.aborted = true;
            return 'A';
        }
        prompt = "choose keep, take or abort: ";
    }
}

// puts a line after its anchor or at the end when that line is gone
// 0 means the top and the used anchor is the line it really went after
SAVL_Node* placeLine(MergeState& ms, uint64_t lineId, uint64_t anchorId, string text, string author, bool& anchorMissing, uint64_t& usedAnchor) {
    SAVL_Node* anchor = nullptr;
    anchorMissing = false;
    if (anchorId != 0) {
        anchor = textFind(ms.work, anchorId);
        if (anchor == nullptr) {
            anchorMissing = true;
            anchor = ms.work.tree.last();
        }
    }
    usedAnchor = 0;
    if (anchor != nullptr) {
        usedAnchor = anchor->lineID;
    }
    return textInsert(ms.work, anchor, lineId, text, author);
}

void recordInsert(MergeState& ms, SAVL_Node* node, uint64_t usedAnchor) {
    ms.applied.push(makeInsert(node->lineID, usedAnchor, node->line_text, node->author));
    ms.nApplied++;
    warnBlocked(ms.blockFilter, ms.blockedWords, ms.state, node->line_text, ms.work.tree.rank(node));
}

// the old text comes from the working copy so the op can be undone correctly
void deleteAndRecord(MergeState& ms, SAVL_Node* node) {
    SAVL_Node* above = ms.work.tree.predecessor(node);
    uint64_t aboveId = 0;
    if (above != nullptr) {
        aboveId = above->lineID;
    }
    ms.applied.push(makeDelete(node->lineID, aboveId, node->line_text, node->author));
    ms.nApplied++;
    textErase(ms.work, node);
}

void editAndRecord(MergeState& ms, SAVL_Node* node, string text, string author) {
    ms.applied.push(makeEdit(node->lineID, node->line_text, text, node->author, author));
    ms.nApplied++;
    textEdit(ms.work, node, text, author);
    warnBlocked(ms.blockFilter, ms.blockedWords, ms.state, text, ms.work.tree.rank(node));
}

// insert rows
// the line already exists so skip
// the anchor exists or is 0 so insert right after it
// the anchor is gone so append at the end with a note
void replayInsert(MergeState& ms, OP op) {
    if (textFind(ms.work, op.LineId) != nullptr) {
        ms.nSkipped++;
        return;
    }

    bool anchorMissing = false;
    uint64_t usedAnchor = 0;
    SAVL_Node* node = placeLine(ms, op.LineId, op.anchorID, op.newText, op.NewAuthor, anchorMissing, usedAnchor);

    if (anchorMissing) {
        cout << "note: L" << op.LineId << " appended at the end because its anchor L"
            << op.anchorID << " no longer exists" << endl;
        ms.nNoted++;
    }
    recordInsert(ms, node, usedAnchor);
}

// delete rows
// the line is already missing so skip
// the target edited the line so it is a conflict
void replayDelete(MergeState& ms, OP op) {
    SAVL_Node* node = textFind(ms.work, op.LineId);
    if (node == nullptr) {
        ms.nSkipped++;
        return;
    }

    Touch t;
    bool touchedLine = findTouch(ms, op.LineId, t);
    if (touchedLine && t.edited) {
        char answer = decide(ms, op.LineId, "delete vs edit", quoted(node->line_text), "(deleted)");
        if (answer == 'A') {
            return;
        }
        if (answer == 'K') {
            ms.nKept++;
            return;
        }
    }
    deleteAndRecord(ms, node);
}

// edit rows
// the new text equals the current text so skip
// the line is missing and the target never deleted it so skip
// the line is missing because the target deleted it so it is a conflict
// the target edited it to a different text so it is a conflict
void replayEdit(MergeState& ms, OP op) {
    SAVL_Node* node = textFind(ms.work, op.LineId);
    if (node != nullptr && node->line_text == op.newText) {
        ms.nSkipped++;
        return;
    }

    Touch t;
    bool touchedLine = findTouch(ms, op.LineId, t);

    if (node == nullptr) {
        if (!touchedLine || !t.deleted) {
            ms.nSkipped++;
            return;
        }
        char answer = decide(ms, op.LineId, "edit vs delete", "(deleted)", quoted(op.newText));
        if (answer == 'A') {
            return;
        }
        if (answer == 'K') {
            ms.nKept++;
            return;
        }

        // take puts the line back after the line that was above it
        bool anchorMissing = false;
        uint64_t usedAnchor = 0;
        SAVL_Node* back = placeLine(ms, op.LineId, t.prevId, op.newText, op.NewAuthor, anchorMissing, usedAnchor);
        recordInsert(ms, back, usedAnchor);
        return;
    }

    if (touchedLine && t.edited) {
        char answer = decide(ms, op.LineId, "edit vs edit", quoted(node->line_text), quoted(op.newText));
        if (answer == 'A') {
            return;
        }
        if (answer == 'K') {
            ms.nKept++;
            return;
        }
    }
    editAndRecord(ms, node, op.newText, op.NewAuthor);
}

void replayOp(MergeState& ms, OP op) {
    if (op.type == 'I') {
        replayInsert(ms, op);
    }
    else if (op.type == 'D') {
        replayDelete(ms, op);
    }
    else {
        replayEdit(ms, op);
    }
}

// every line the target edited or deleted since the common ancestor
// must run right after common ancestor so the ancestor marks are fresh
void buildTouchedSet(CommitDAG& dag, MergeState& ms, Commit* targetHead) {
    Commit* c = targetHead;
    while (c != nullptr && !dag.isAncestorOfB(c)) {
        // newest op first so a delete keeps its most recent line above
        for (int i = c->ops.getSize() - 1; i >= 0; i--) {
            OP op = c->ops.get(i);
            if (op.type == 'I') {
                continue;
            }

            Touch t;
            findTouch(ms, op.LineId, t);
            if (op.type == 'E') {
                t.edited = true;
            }
            if (op.type == 'D' && !t.deleted) {
                t.deleted = true;
                t.prevId = op.anchorID;
            }
            ms.touched.insert(op.LineId, t);
        }
        c = c->parent1;
    }
}

// the incoming commits since the common ancestor pushed so they come out oldest first
// first parents are enough because a merge commit already holds the ops it applied
void collectIncoming(CommitDAG& dag, MyStack& stack, Commit* incomingHead) {
    Commit* c = incomingHead;
    while (c != nullptr && !dag.isAncestorOfA(c)) {
        stack.push(c->CommitID);
        c = c->parent1;
    }
}

void cmdMerge(NaryTree& tree, CommitDAG& dag, BPlusTree& index, LinkGraph& links, LinkGraph& embeds, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, CountingBloom& blockFilter, HashMap<bool>& blockedWords, State& state, string incomingPath, string targetPath) {
    TreeNode* incoming = findDocument(tree, state, incomingPath);
    if (incoming == nullptr) {
        return;
    }
    TreeNode* target = findDocument(tree, state, targetPath);
    if (target == nullptr) {
        return;
    }

    if (incoming == target) {
        cout << "error: a document cannot be merged into itself" << endl;
        return;
    }
    if (refuseIfStaged(incoming)) {
        return;
    }
    if (refuseIfStaged(target)) {
        return;
    }

    Document* targetDoc = target->doc;
    Commit* targetHead = targetDoc->head;
    Commit* incomingHead = incoming->doc->head;

    // a is the target and b is the incoming document in the ancestor marks
    RingQueue<int> aheadTarget;
    RingQueue<int> aheadIncoming;
    Commit* lca = dag.commonAncestor(targetHead, incomingHead, aheadTarget, aheadIncoming);
    if (lca == nullptr) {
        cout << "error: " << target->name << " and " << incoming->name << " share no common ancestor" << endl;
        return;
    }
    if (dag.isAncestorOfA(incomingHead)) {
        cout << "already up to date" << endl;
        return;
    }

    MergeState ms(blockFilter, blockedWords, state);
    textCopy(ms.work, targetDoc->text);
    buildTouchedSet(dag, ms, targetHead);
    MyStack stack(16);
    collectIncoming(dag, stack, incomingHead);

    while (!stack.isEmpty() && !ms.aborted) {
        Commit* c = dag.getMyCommit(stack.peek());
        stack.pop();
        for (int i = 0; i < c->ops.getSize() && !ms.aborted; i++) {
            replayOp(ms, c->ops.get(i));
        }
    }

    if (ms.aborted) {
        cout << "merge aborted, nothing changed" << endl;
        return;
    }
    if (textCount(ms.work) > MAX_LINES) {
        cout << "error: merge would exceed 5000 lines; nothing changed" << endl;
        return;
    }

    int id = target->fileID;
    string folder = folderPathOf(tree, target);
    if (!applyRefChanges(embeds, true, id, folder, ms.applied, pathTable)) {
        cout << "error: merge rejected, it would create an embed cycle" << endl;
        cout << "  " << cycleText(embeds, tree, state, filesById) << endl;
        return;
    }

    textCopy(targetDoc->text, ms.work);
    targetDoc->head = trackCommit(state, dag.saveMerge(targetHead, incomingHead, ms.applied, state.tick));
    indexOps(index, id, ms.applied);
    applyRefChanges(links, false, id, folder, ms.applied, pathTable);
    target->lastModified = state.tick;

    cout << "merged " << incoming->name << " into " << target->name << " as c" << targetDoc->head->CommitID
        << ": " << ms.nApplied << " applied, " << ms.nSkipped << " skipped, "
        << ms.nKept << " kept, " << ms.nNoted << " noted" << endl;
}


// search  and the link queries
// binned documents are left out of every answer here

string matchesText(int n) {
    if (n == 1) {
        return "1 match";
    }
    return numberText(n) + " matches";
}

int liveDocumentCount(NaryTree& tree, HashMap<TreeNode*>& filesById, State& state) {
    int count = 0;
    for (int id = 1; id < state.nextFileId; id++) {
        if (liveFileById(tree, filesById, id) != nullptr) {
            count++;
        }
    }
    return count;
}

// prints the postings of a word that belong to live documents
// passed says which documents may be printed and nullptr means all of them
// lines that are not in the working text like a staged deletion are skipped
// gives the number of matches and docs gets the number of documents
int printPostings(NaryTree& tree, HashMap<TreeNode*>& filesById, State& state, Word* word, bool* passed, int& docs) {
    int matches = 0;
    docs = 0;
    int lastFile = -1;

    for (int i = 0; i < word->size; i++) {
        Posting p = word->postings[i];
        TreeNode* file = liveFileById(tree, filesById, p.fileID);
        if (file == nullptr) {
            continue;
        }
        if (passed != nullptr && !passed[p.fileID]) {
            continue;
        }

        LineText& text = file->doc->text;
        SAVL_Node* node = textFind(text, (uint64_t)p.lineID);
        if (node == nullptr) {
            continue;
        }

        cout << shownName(tree, state, file) << ":" << text.tree.rank(node)
            << " [" << node->author << "] " << node->line_text << endl;
        matches++;
        if (p.fileID != lastFile) {
            docs++;
            lastFile = p.fileID;
        }
    }
    return matches;
}

// every live head bloom filter is asked first
// if all of them say no the b plus tree is never touched
void searchWord(NaryTree& tree, BPlusTree& index, HashMap<TreeNode*>& filesById, State& state, string word) {
    int liveCount = liveDocumentCount(tree, filesById, state);
    bool* passed = new bool[state.nextFileId + 1];
    int passedCount = 0;

    for (int id = 0; id <= state.nextFileId; id++) {
        passed[id] = false;
    }
    for (int id = 1; id < state.nextFileId; id++) {
        TreeNode* file = liveFileById(tree, filesById, id);
        if (file == nullptr) {
            continue;
        }
        if (file->doc->head->filter.mightContain(word)) {
            passed[id] = true;
            passedCount++;
        }
    }

    Word* found = nullptr;
    if (passedCount > 0) {
        found = index.find(word);
    }

    int docs = 0;
    int matches = 0;
    if (found != nullptr) {
        matches = printPostings(tree, filesById, state, found, passed, docs);
    }
    delete[] passed;
    passed = nullptr;

    if (matches == 0) {
        cout << "no matches" << endl;
        return;
    }
    cout << matchesText(matches) << " in " << plural(docs, "document")
        << " (bloom: " << passedCount << " of " << plural(liveCount, "document") << " passed)" << endl;
}

// bloom filters cannot help a prefix so the leaves of the b plus tree are scanned
void searchPrefix(NaryTree& tree, BPlusTree& index, HashMap<TreeNode*>& filesById, State& state, string prefix) {
    Word merged("");
    index.prefixScan(prefix, merged);

    int docs = 0;
    int matches = printPostings(tree, filesById, state, &merged, nullptr, docs);
    if (matches == 0) {
        cout << "no matches" << endl;
        return;
    }
    cout << matchesText(matches) << " in " << plural(docs, "document")
        << " (bloom: skipped for prefix queries)" << endl;
}

void cmdSearch(NaryTree& tree, BPlusTree& index, HashMap<TreeNode*>& filesById, State& state, string term, bool wasQuoted) {
    bool isPrefix = term.length() > 1 && term[term.length() - 1] == '*';
    string core = term;
    if (isPrefix) {
        core = term.substr(0, term.length() - 1);
    }

    if (wasQuoted || !isWordText(core)) {
        cout << "error: search takes one word or a prefix ending in *" << endl;
        return;
    }

    core = lowerWord(core);
    if (isPrefix) {
        searchPrefix(tree, index, filesById, state, core);
    }
    else {
        searchWord(tree, index, filesById, state, core);
    }
}

void cmdBacklinks(NaryTree& tree, LinkGraph& links, HashMap<TreeNode*>& filesById, State& state) {
    if (!needOpenDocument(state)) {
        return;
    }
    int me = state.currentDoc->fileID;
    for (int i = 0; i < links.inCount(me); i++) {
        cout << shownNameById(tree, state, filesById, links.inAt(me, i)) << endl;
    }
}

// every document within h links found by breadth first search
void cmdRelated(NaryTree& tree, LinkGraph& links, HashMap<TreeNode*>& filesById, State& state, int h) {
    if (!needOpenDocument(state)) {
        return;
    }
    LGArray<int> ids;
    LGArray<int> dists;
    links.related(state.currentDoc->fileID, h, ids, dists);
    for (int i = 0; i < ids.size(); i++) {
        cout << dists.get(i) << " " << shownNameById(tree, state, filesById, ids.get(i)) << endl;
    }
}

// every link or embed whose target does not exist in file id order
void cmdBroken(NaryTree& tree, LinkGraph& links, LinkGraph& embeds, HashMap<TreeNode*>& filesById, State& state) {
    for (int id = 1; id < state.nextFileId; id++) {
        TreeNode* file = liveFileById(tree, filesById, id);
        if (file == nullptr) {
            continue;
        }

        for (int i = 0; i < links.unresolvedCount(id); i++) {
            cout << shownName(tree, state, file) << " -> "
                << shownPath(tree, state, links.unresolvedPath(id, i)) << " (link)" << endl;
        }
        for (int i = 0; i < embeds.unresolvedCount(id); i++) {
            cout << shownName(tree, state, file) << " -> "
                << shownPath(tree, state, embeds.unresolvedPath(id, i)) << " (embed)" << endl;
        }
    }
}

// live documents nobody links to and embeds do not count
void cmdOrphans(NaryTree& tree, LinkGraph& links, HashMap<TreeNode*>& filesById, State& state) {
    LGArray<int> result;
    links.orphans(result);
    for (int i = 0; i < result.size(); i++) {
        cout << shownNameById(tree, state, filesById, result.get(i)) << endl;
    }
}


// similar k percent of section 5.10
// a shingle is 3 tokens in a row joined by single spaces
// each document gets a bloom filter of its shingles with m = 10n bits and k = 7
// the bloom answer is the estimate and the exact set gives the true value

struct ShingleSet {
    int fileId;
    RingQueue<string> list; // every distinct shingle once
    HashMap<bool> exact; // the same shingles for exact lookups
    BloomFilter* filter;

    ShingleSet() {
        fileId = 0;
        filter = nullptr;
    }

    ~ShingleSet() {
        delete filter;
        filter = nullptr;
    }

    ShingleSet(const ShingleSet&) = delete;
    ShingleSet& operator=(const ShingleSet&) = delete;
};

// the tokens of every line are joined in line order so a shingle can span two lines
// gives nullptr when the document has fewer than 3 tokens
ShingleSet* buildShingles(TreeNode* file) {
    RingQueue<string> tokens;
    SAVL& t = file->doc->text.tree;
    for (int i = 1; i <= t.count(); i++) {
        allTokens(t.select(i)->line_text, tokens);
    }
    if (tokens.getSize() < 3) {
        return nullptr;
    }

    ShingleSet* set = new ShingleSet();
    set->fileId = file->fileID;
    for (int i = 0; i + 2 < tokens.getSize(); i++) {
        string shingle = tokens.get(i) + " " + tokens.get(i + 1) + " " + tokens.get(i + 2);
        if (set->exact.contains(shingle)) {
            continue;
        }
        set->exact.insert(shingle, true);
        set->list.push(shingle);
    }

    int n = set->list.getSize();
    set->filter = new BloomFilter((uint64_t)(10 * n), 7);
    for (int i = 0; i < n; i++) {
        set->filter->add(set->list.get(i));
    }
    return set;
}

// how many shingles of a the filter of b says are present
int estimateFound(ShingleSet* a, ShingleSet* b) {
    int found = 0;
    for (int i = 0; i < a->list.getSize(); i++) {
        if (b->filter->mightContain(a->list.get(i))) {
            found++;
        }
    }
    return found;
}

int exactFound(ShingleSet* a, ShingleSet* b) {
    int found = 0;
    for (int i = 0; i < a->list.getSize(); i++) {
        if (b->exact.contains(a->list.get(i))) {
            found++;
        }
    }
    return found;
}

// a whole percent with halves going up
int roundedPercent(int found, int total) {
    return (200 * found + total) / (2 * total);
}

// the score of a pair is the larger of the two directions
// so a short text copied into a long one is still caught
double pairScore(int foundAB, int totalA, int foundBA, int totalB, int& found, int& total) {
    double ab = (double)foundAB / totalA;
    double ba = (double)foundBA / totalB;
    if (ab >= ba) {
        found = foundAB;
        total = totalA;
        return ab;
    }
    found = foundBA;
    total = totalB;
    return ba;
}

int exactPercent(ShingleSet* a, ShingleSet* b) {
    int ab = exactFound(a, b);
    int ba = exactFound(b, a);
    int na = a->list.getSize();
    int nb = b->list.getSize();
    // ab over na against ba over nb without dividing
    if ((long long)ab * nb >= (long long)ba * na) {
        return roundedPercent(ab, na);
    }
    return roundedPercent(ba, nb);
}

void printSimilarRow(NaryTree& tree, CommitDAG& dag, HashMap<TreeNode*>& filesById, State& state, int rank, ShingleSet* sa, ShingleSet* sb) {
    TreeNode* fa = liveFileById(tree, filesById, sa->fileId);
    TreeNode* fb = liveFileById(tree, filesById, sb->fileId);

    int found = 0;
    int total = 1;
    pairScore(estimateFound(sa, sb), sa->list.getSize(), estimateFound(sb, sa), sb->list.getSize(), found, total);

    string note = "";
    RingQueue<int> aheadA;
    RingQueue<int> aheadB;
    Commit* lca = dag.commonAncestor(fa->doc->head, fb->doc->head, aheadA, aheadB);
    if (lca != nullptr) {
        note = "fork-related (LCA c" + numberText(lca->CommitID) + ")";
    }

    string row = padRight(numberText(rank), 5) + padRight(shownName(tree, state, fa), 14) + padRight(shownName(tree, state, fb), 16) + padRight(numberText(roundedPercent(found, total)) + "%", 13);
    string exactText = numberText(exactPercent(sa, sb)) + "%";
    if (note == "") {
        row += exactText;
    }
    else {
        row += padRight(exactText, 8) + note;
    }
    cout << row << endl;
}

void cmdSimilar(NaryTree& tree, CommitDAG& dag, HashMap<TreeNode*>& filesById, State& state, int k, int threshold) {
    ShingleSet** sets = new ShingleSet * [state.nextFileId + 1];
    int count = 0;
    for (int id = 1; id < state.nextFileId; id++) {
        TreeNode* file = liveFileById(tree, filesById, id);
        if (file == nullptr) {
            continue;
        }
        ShingleSet* set = buildShingles(file);
        if (set != nullptr) {
            sets[count++] = set;
        }
    }

    // every pair with a before b and the best k kept in a min heap
    // the root is the weakest kept pair so a better pair replaces it
    int startSize = k < 1225 ? k : 1225;
    MinHeap heap(startSize);
    int visit = 0;
    for (int a = 0; a < count; a++) {
        for (int b = a + 1; b < count; b++) {
            visit++;
            int found = 0;
            int total = 1;
            double score = pairScore(estimateFound(sets[a], sets[b]), sets[a]->list.getSize(), estimateFound(sets[b], sets[a]), sets[b]->list.getSize(), found, total);

            // at least the threshold means found times 100 is at least threshold times total
            if ((long long)found * 100 < (long long)threshold * total) {
                continue;
            }

            myPair p;
            p.fileA = a;
            p.fileB = b;
            p.visit = visit;
            p.score = score;

            if (heap.getSize() < k) {
                heap.insert(p);
            }
            else if (score > heap.getMinimum().score) {
                heap.deleteValue();
                heap.insert(p);
            }
        }
    }

    // the heap gives weakest first so it is printed backwards
    int kept = heap.getSize();
    myPair* report = new myPair[kept + 1];
    for (int i = 0; i < kept; i++) {
        report[i] = heap.getMinimum();
        heap.deleteValue();
    }

    if (kept == 0) {
        cout << "no pairs at or above " << threshold << "%" << endl;
    }
    else {
        cout << "rank " << padRight("A", 14) << padRight("B", 16) << padRight("bloom", 13)
            << padRight("exact", 8) << "note" << endl;
        for (int i = 0; i < kept; i++) {
            myPair p = report[kept - 1 - i];
            printSimilarRow(tree, dag, filesById, state, i + 1, sets[p.fileA], sets[p.fileB]);
        }
    }

    delete[] report;
    report = nullptr;
    for (int i = 0; i < count; i++) {
        delete sets[i];
        sets[i] = nullptr;
    }
    delete[] sets;
    sets = nullptr;
}


// the blocklist 
// the counting filter sits in front of the exact set of blocked words

bool goodBlockWord(string word) {
    if (!isWordText(word)) {
        cout << "error: a blocked word may contain only letters and digits" << endl;
        return false;
    }
    return true;
}

void cmdBlock(CountingBloom& blockFilter, HashMap<bool>& blockedWords, LGArray<string>& blockedList, string word) {
    if (!goodBlockWord(word)) {
        return;
    }
    word = lowerWord(word);
    if (blockedWords.contains(word)) {
        cout << "error: " << word << " is already blocked" << endl;
        return;
    }
    blockedWords.insert(word, true);
    blockedList.push(word);
    blockFilter.add(word);
    cout << "blocked " << word << endl;
}

void cmdUnblock(CountingBloom& blockFilter, HashMap<bool>& blockedWords, LGArray<string>& blockedList, string word) {
    if (!goodBlockWord(word)) {
        return;
    }
    word = lowerWord(word);
    if (!blockedWords.contains(word)) {
        cout << "error: " << word << " is not blocked" << endl;
        return;
    }
    blockedWords.remove(word);
    for (int i = 0; i < blockedList.size(); i++) {
        if (blockedList.get(i) == word) {
            blockedList.removeAt(i);
            break;
        }
    }
    blockFilter.remove(word); // a counter at 15 is never lowered
    cout << "unblocked " << word << endl;
}

// the blocked words a to z and how many exact lookups the filter saved
void cmdBlocked(LGArray<string>& blockedList, State& state) {
    int count = blockedList.size();
    string* words = new string[count + 1];
    for (int i = 0; i < count; i++) {
        words[i] = blockedList.get(i);
    }
    sortWords(words, count);

    for (int i = 0; i < count; i++) {
        cout << words[i] << endl;
    }
    cout << "exact lookups avoided: " << state.lookupsAvoided << endl;
    delete[] words;
    words = nullptr;
}


// fptest bloom or counting m k n
// adds w0 to w(n-1) then asks x0 to x9999 that were never added
// every yes is a false positive

void printRates(int m, int k, int n, int positives) {
    double formula = powerByHand(1.0 - expByHand(-(double)k * n / (double)m), k);
    cout << "formula : " << percentText(formula) << "    (1 - e^(-kn/m))^k" << endl;
    cout << "measured : " << percentText(positives / 10000.0)
        << "   (" << positives << " of 10000 queries answered \"probably present\")" << endl;
}

void cmdFptest(string kind, int m, int k, int n) {
    cout << "fptest " << kind << " m=" << m << " k=" << k << " n=" << n << endl;

    if (kind == "bloom") {
        BloomFilter filter((uint64_t)m, k);
        for (int i = 0; i < n; i++) {
            filter.add("w" + numberText(i));
        }
        int positives = 0;
        for (int i = 0; i < 10000; i++) {
            if (filter.mightContain("x" + numberText(i))) {
                positives++;
            }
        }
        printRates(m, k, n, positives);
    }
    else {
        CountingBloom filter((uint64_t)m, k);
        for (int i = 0; i < n; i++) {
            filter.add("w" + numberText(i));
        }
        int positives = 0;
        for (int i = 0; i < 10000; i++) {
            if (filter.mightContain("x" + numberText(i))) {
                positives++;
            }
        }
        printRates(m, k, n, positives);
        cout << "saturated counters: " << filter.saturatedCount() << endl;
    }
}


// the invariant checker 
// after check on it runs after every command
// on the first broken rule it prints the failure and the program stops

bool failRule(State& state, string name, string detail) {
    cout.clear(); // the fuzzer hides output so make sure this line shows
    cout << "INVARIANT FAILED: " << name << ": " << detail << endl;
    state.checkFailed = true;
    return false;
}

// rule 1 every avl tree is balanced with correct sizes heights and parent pointers
// and the line id map holds exactly the lines of the tree

// height and size get the real values of this subtree
bool checkAvlNode(SAVL_Node* node, SAVL_Node* parent, char pos, int& height, int& size, string& why) {
    if (node == nullptr) {
        height = 0;
        size = 0;
        return true;
    }
    string name = "node L" + numberText((long long)node->lineID);
    if (node->parent != parent) {
        why = name + ", wrong parent";
        return false;
    }
    if (node->Pos != pos) {
        why = name + ", wrong side mark";
        return false;
    }

    int hl = 0;
    int sl = 0;
    int hr = 0;
    int sr = 0;
    if (!checkAvlNode(node->left_child, node, 'L', hl, sl, why)) {
        return false;
    }
    if (!checkAvlNode(node->right_child, node, 'R', hr, sr, why)) {
        return false;
    }

    height = 1 + (hl > hr ? hl : hr);
    size = 1 + sl + sr;
    int balance = hl - hr;

    if (balance > 1 || balance < -1) {
        why = name + ", balance factor " + numberText(balance);
        return false;
    }
    if (node->height != height) {
        why = name + ", wrong height";
        return false;
    }
    if (node->subtree_size != size) {
        why = name + ", wrong size";
        return false;
    }
    return true;
}

bool checkOneText(State& state, TreeNode* file) {
    LineText& t = file->doc->text;
    int height = 0;
    int size = 0;
    string why;
    if (!checkAvlNode(t.tree.Root, nullptr, '0', height, size, why)) {
        return failRule(state, "avl-balance", file->name + ", " + why);
    }
    if (t.lines.size() != t.tree.count()) {
        return failRule(state, "line-map", file->name + " map has " + numberText(t.lines.size()) + " lines and the tree has " + numberText(t.tree.count()));
    }
    for (int i = 1; i <= t.tree.count(); i++) {
        SAVL_Node* node = t.tree.select(i);
        if (textFind(t, node->lineID) != node) {
            return failRule(state, "line-map", file->name + " L" + numberText((long long)node->lineID) + " is not mapped to its node");
        }
        if (t.tree.rank(node) != i) {
            return failRule(state, "avl-rank", file->name + " rank of line " + numberText(i) + " is wrong");
        }
    }
    return true;
}

bool checkTexts(HashMap<TreeNode*>& filesById, State& state) {
    for (int id = 1; id < state.nextFileId; id++) {
        TreeNode* file = fileById(filesById, id);
        if (file == nullptr) {
            continue;
        }
        if (!checkOneText(state, file)) {
            return false;
        }
    }
    return true;
}

// rule 2 the dag is acyclic with correct depths
// reference counts equal children plus heads and every head exists

bool checkDag(CommitDAG& dag, HashMap<TreeNode*>& filesById, State& state) {
    int limit = state.highestCommit + 1;
    int* expected = new int[limit + 1];
    for (int i = 0; i <= limit; i++) {
        expected[i] = 0;
    }

    string rule = "";
    string detail = "";

    for (int id = 1; id < state.nextFileId && rule == ""; id++) {
        TreeNode* file = fileById(filesById, id);
        if (file == nullptr) {
            continue;
        }
        Commit* head = file->doc->head;
        if (head == nullptr || dag.getMyCommit(head->CommitID) != head) {
            rule = "dag-head";
            detail = file->name + " has a head that does not exist";
        }
        else {
            expected[head->CommitID]++;
        }
    }

    for (int id = 1; id < limit && rule == ""; id++) {
        Commit* c = dag.getMyCommit(id);
        if (c == nullptr) {
            continue;
        }
        Commit* parents[2] = { c->parent1, c->parent2 };
        int deepest = -1;

        for (int i = 0; i < 2 && rule == ""; i++) {
            Commit* p = parents[i];
            if (p == nullptr) {
                continue;
            }
            // a parent is always older so its id is smaller and there is no cycle
            if (p->CommitID >= id || dag.getMyCommit(p->CommitID) != p) {
                rule = "dag-acyclic";
                detail = "c" + numberText(id) + " has a bad parent";
            }
            else {
                expected[p->CommitID]++;
                if (p->depth > deepest) {
                    deepest = p->depth;
                }
            }
        }

        int depth = deepest + 1; // a root has no parent so this gives 0
        if (rule == "" && c->depth != depth) {
            rule = "dag-depth";
            detail = "c" + numberText(id) + " has depth " + numberText(c->depth) + " but should have " + numberText(depth);
        }
    }

    for (int id = 1; id < limit && rule == ""; id++) {
        Commit* c = dag.getMyCommit(id);
        if (c == nullptr) {
            continue;
        }
        if (c->refCount != expected[id]) {
            rule = "dag-refcount";
            detail = "c" + numberText(id) + " count " + numberText(c->refCount) + " but children plus heads is " + numberText(expected[id]);
        }
    }

    delete[] expected;
    expected = nullptr;
    if (rule != "") {
        return failRule(state, rule, detail);
    }
    return true;
}

// the index and the graphs follow saved text
// so the checker rebuilds the saved text of every file from its head

LineText** buildSavedTexts(CommitDAG& dag, HashMap<TreeNode*>& filesById, State& state) {
    LineText** saved = new LineText * [state.nextFileId + 1];
    for (int id = 0; id <= state.nextFileId; id++) {
        saved[id] = nullptr;
    }
    for (int id = 1; id < state.nextFileId; id++) {
        TreeNode* file = fileById(filesById, id);
        if (file == nullptr) {
            continue;
        }
        saved[id] = new LineText();
        recoverText(dag, *saved[id], file->doc->head);
    }
    return saved;
}

void freeSavedTexts(LineText** saved, State& state) {
    for (int id = 0; id <= state.nextFileId; id++) {
        delete saved[id];
        saved[id] = nullptr;
    }
    delete[] saved;
    saved = nullptr;
}

// rule 3 every token of a saved line has a posting for that line
// and every posting points at a saved line that has the word

bool textHasToken(string text, string token) {
    StringList words;
    getDistinctTokens(text, words);
    return words.contains(token);
}

bool checkWordPostings(Word* w, LineText** saved, State& state) {
    for (int k = 0; k < w->size; k++) {
        Posting p = w->postings[k];
        LineText* text = nullptr;
        if (p.fileID >= 1 && p.fileID < state.nextFileId) {
            text = saved[p.fileID];
        }
        SAVL_Node* node = nullptr;
        if (text != nullptr) {
            node = textFind(*text, (uint64_t)p.lineID);
        }
        if (node == nullptr || !textHasToken(node->line_text, w->text)) {
            return failRule(state, "bplus-posting", w->text + " points at F" + numberText(p.fileID) + " L" + numberText(p.lineID) + " which does not have it");
        }
    }
    return true;
}

bool wordHasPosting(Word* w, int fileId, uint64_t lineId) {
    if (w == nullptr) {
        return false;
    }
    for (int k = 0; k < w->size; k++) {
        if (w->postings[k].fileID == fileId && (uint64_t)w->postings[k].lineID == lineId) {
            return true;
        }
    }
    return false;
}

bool checkIndex(BPlusTree& index, LineText** saved, State& state) {
    HashMap<bool> checkedWords; // each word has its postings checked only once
    for (int id = 1; id < state.nextFileId; id++) {
        if (saved[id] == nullptr) {
            continue;
        }
        LineText& t = *saved[id];
        for (int i = 1; i <= textCount(t); i++) {
            SAVL_Node* line = t.tree.select(i);
            StringList words;
            getDistinctTokens(line->line_text, words);
            for (int j = 0; j < words.size; j++) {
                Word* w = index.find(words.items[j]);
                if (!wordHasPosting(w, id, line->lineID)) {
                    return failRule(state, "bplus-posting", words.items[j] + " has no posting for F" + numberText(id) + " L" + numberText((long long)line->lineID));
                }
                if (checkedWords.contains(words.items[j])) {
                    continue;
                }
                checkedWords.insert(words.items[j], true);
                if (!checkWordPostings(w, saved, state)) {
                    return false;
                }
            }
        }
    }
    return true;
}

// rule 4 no head bloom filter has a false negative
bool checkBlooms(NaryTree& tree, HashMap<TreeNode*>& filesById, LineText** saved, State& state) {
    for (int id = 1; id < state.nextFileId; id++) {
        TreeNode* file = liveFileById(tree, filesById, id);
        if (file == nullptr) {
            continue;
        }
        LineText& t = *saved[id];
        for (int i = 1; i <= textCount(t); i++) {
            StringList words;
            getDistinctTokens(t.tree.select(i)->line_text, words);
            for (int j = 0; j < words.size; j++) {
                if (!file->doc->head->filter.mightContain(words.items[j])) {
                    return failRule(state, "bloom-false-negative", file->name + " head filter misses " + words.items[j]);
                }
            }
        }
    }
    return true;
}

// rule 5 both graphs equal graphs rebuilt from the saved text
// and the embed graph has no cycle

bool checkOneGraph(NaryTree& tree, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, LinkGraph& real, bool isEmbed, string name, LineText** saved, State& state) {
    LinkGraph fresh;
    for (int id = 1; id < state.nextFileId; id++) {
        if (liveFileById(tree, filesById, id) != nullptr) {
            fresh.addVertex(id);
        }
    }
    for (int id = 1; id < state.nextFileId; id++) {
        TreeNode* file = liveFileById(tree, filesById, id);
        if (file == nullptr) {
            continue;
        }
        addAllRefs(fresh, isEmbed, id, folderPathOf(tree, file), *saved[id], pathTable);
    }

    if (!real.mirrorOk()) {
        return failRule(state, name, "out and in lists do not mirror each other");
    }
    if (!real.sameAs(fresh) || !fresh.sameAs(real)) {
        return failRule(state, name, "differs from a graph rebuilt from saved text");
    }
    return true;
}

bool checkEmbedCycles(NaryTree& tree, LinkGraph& embeds, HashMap<TreeNode*>& filesById, State& state) {
    for (int u = 1; u < state.nextFileId; u++) {
        if (liveFileById(tree, filesById, u) == nullptr) {
            continue;
        }
        for (int i = 0; i < embeds.outCount(u); i++) {
            // the edge u to v closes a cycle when v can reach u
            if (embeds.wouldCreateCycle(u, embeds.outAt(u, i))) {
                return failRule(state, "embed-cycle", cycleText(embeds, tree, state, filesById));
            }
        }
    }
    return true;
}

// rule 6 every blocked word has all its counters above 0 and no counter is above 15
bool checkBlocklist(CountingBloom& blockFilter, LGArray<string>& blockedList, State& state) {
    for (int i = 0; i < blockedList.size(); i++) {
        if (!blockFilter.mightContain(blockedList.get(i))) {
            return failRule(state, "blocklist", blockedList.get(i) + " has a counter at 0");
        }
    }
    for (uint64_t p = 0; p < blockFilter.counterCount(); p++) {
        if (blockFilter.counterAt(p) > 15) {
            return failRule(state, "blocklist", "counter above 15");
        }
    }
    return true;
}

// gives false at the first broken rule
bool runChecks(NaryTree& tree, CommitDAG& dag, BPlusTree& index, LinkGraph& links, LinkGraph& embeds, CountingBloom& blockFilter, LGArray<string>& blockedList, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, State& state) {
    if (!checkTexts(filesById, state)) {
        return false;
    }
    if (!checkDag(dag, filesById, state)) {
        return false;
    }

    LineText** saved = buildSavedTexts(dag, filesById, state);
    bool ok = checkIndex(index, saved, state) && checkBlooms(tree, filesById, saved, state) && checkOneGraph(tree, pathTable, filesById, links, false, "link-graph", saved, state) && checkOneGraph(tree, pathTable, filesById, embeds, true, "embed-graph", saved, state);
    freeSavedTexts(saved, state);
    saved = nullptr;
    if (!ok) {
        return false;
    }

    if (!checkEmbedCycles(tree, embeds, filesById, state)) {
        return false;
    }
    return checkBlocklist(blockFilter, blockedList, state);
}



// fuzz seed count starts from empty structures and runs count random but valid commands
// with the checker on and writes every command to fuzz_seed.txt
// run fuzz_seed.txt replays the same run because time is a counter

string fuzzWord(State& state) {
    string words[12] = { "eggs", "flour", "honey", "maple", "milk", "spam",
                        "tea", "jam", "bread", "salt", "rice", "soup" };
    return words[fuzzPick(state, 12)];
}

string fuzzAuthor(State& state) {
    string authors[3] = { "alice", "bob", "carol" };
    return authors[fuzzPick(state, 3)];
}

string fuzzDocName(State& state) {
    return "f" + numberText(fuzzPick(state, 12)) + ".txt";
}

// a name not taken in the current folder or empty when a few tries all hit taken names
string fuzzFreeName(NaryTree& tree, State& state) {
    for (int tries = 0; tries < 6; tries++) {
        string name = fuzzDocName(state);
        if (tree.findChild(state.currentFolder, name) == nullptr) {
            return name;
        }
    }
    return "";
}

// a document here that shares history with the open one and has nothing staged
string fuzzMergePartner(CommitDAG& dag, State& state, RingQueue<TreeNode*>& here) {
    RingQueue<TreeNode*> partners;
    for (int i = 0; i < here.getSize(); i++) {
        TreeNode* f = here.get(i);
        if (f == state.currentDoc || f->doc->staged.getSize() > 0) {
            continue;
        }
        RingQueue<int> a;
        RingQueue<int> b;
        if (dag.commonAncestor(state.currentDoc->doc->head, f->doc->head, a, b) != nullptr) {
            partners.push(f);
        }
    }
    if (partners.getSize() == 0) {
        return "";
    }
    return partners.get(fuzzPick(state, partners.getSize()))->name;
}

// a short line of words and sometimes a link
string fuzzText(State& state) {
    string text = fuzzWord(state);
    int more = fuzzPick(state, 4);
    for (int i = 0; i < more; i++) {
        text += " " + fuzzWord(state);
    }
    if (fuzzPick(state, 8) == 0) {
        text += " [[" + fuzzDocName(state) + "]]";
    }
    return "\"" + text + "\"";
}

void filesHere(State& state, RingQueue<TreeNode*>& out) {
    for (int i = 0; i < state.currentFolder->children.getCount(); i++) {
        TreeNode* child = state.currentFolder->children.get(i);
        if (!child->isFolder) {
            out.push(child);
        }
    }
}

// one random command that makes sense for the current state
string fuzzCommand(NaryTree& tree, CommitDAG& dag, State& state) {
    RingQueue<TreeNode*> here;
    filesHere(state, here);
    int hereCount = here.getSize();

    if (state.currentDoc == nullptr) {
        if (hereCount == 0 || fuzzPick(state, 5) == 0) {
            return "new " + fuzzDocName(state);
        }
        return "open " + here.get(fuzzPick(state, hereCount))->name;
    }

    string me = state.currentDoc->name;
    string other = me;
    if (hereCount > 0) {
        other = here.get(fuzzPick(state, hereCount))->name;
    }
    int lines = textCount(state.currentDoc->doc->text);
    bool staged = state.currentDoc->doc->staged.getSize() > 0;
    int r = fuzzPick(state, 100);

    // a staged document cannot fork or merge so it saves or discards first
    string finishEdits = "save";
    if (fuzzPick(state, 3) == 0) {
        finishEdits = "discard";
    }

    // every random part is picked here one at a time
    // so the order is the same on every compiler and fuzz files match on windows and linux
    string author = fuzzAuthor(state);
    string text = fuzzText(state);
    int insertAt = 1 + fuzzPick(state, lines + 1);
    int lineAt = 1;
    if (lines > 0) {
        lineAt = 1 + fuzzPick(state, lines);
    }

    if (r < 20) {
        return "as " + author + " add " + text;
    }
    if (r < 27) {
        return "as " + author + " insert " + numberText(insertAt) + " " + text;
    }
    if (r < 37 && lines > 0) {
        return "as " + author + " edit " + numberText(lineAt) + " " + text;
    }
    if (r < 43 && lines > 0) {
        return "as " + author + " delete " + numberText(lineAt);
    }
    if (r < 52) {
        return "save";
    }
    if (r < 54) {
        return "discard";
    }
    if (r < 57) {
        string name = fuzzFreeName(tree, state);
        if (name == "") {
            return "open " + other;
        }
        return "new " + name;
    }
    if (r < 61) {
        return "open " + other;
    }
    if (r < 69) {
        string name = fuzzFreeName(tree, state);
        if (staged) {
            return finishEdits;
        }
        if (name == "") {
            return "open " + other;
        }
        return "fork " + me + " " + name;
    }
    if (r < 79) {
        if (staged) {
            return finishEdits;
        }
        string partner = fuzzMergePartner(dag, state, here);
        if (partner == "") {
            return "open " + other;
        }
        return "merge " + partner + " into " + me;
    }
    if (r < 81) {
        if (state.currentFolder != tree.getRoot()) {
            return "cd ..";
        }
        string folder = "d" + numberText(fuzzPick(state, 2));
        if (tree.findChild(state.currentFolder, folder) == nullptr) {
            return "mkdir " + folder;
        }
        return "cd " + folder;
    }
    if (r < 83) {
        if (fuzzPick(state, 2) == 0) {
            return "star " + other;
        }
        return "unstar " + other;
    }
    if (r < 85) {
        return "rm " + other;
    }
    if (r < 87) {
        TreeNode* bin = tree.getBin();
        if (bin->children.getCount() == 0) {
            return "bin";
        }
        return "restore " + numberText(bin->children.get(fuzzPick(state, bin->children.getCount()))->binNumber);
    }
    if (r < 88) {
        return "emptybin";
    }
    if (r < 90) {
        return "as " + author + " embed " + other;
    }
    if (r < 92) {
        if (fuzzPick(state, 2) == 0) {
            return "block " + fuzzWord(state);
        }
        return "unblock " + fuzzWord(state);
    }
    if (r < 94) {
        if (fuzzPick(state, 2) == 0) {
            return "search " + fuzzWord(state);
        }
        return "search " + fuzzWord(state).substr(0, 2) + "*";
    }
    if (r < 95) {
        return "show";
    }
    if (r < 96) {
        return "similar 3 30";
    }
    if (r < 97) {
        return "common " + me + " " + other;
    }
    if (r < 98) {
        int q = fuzzPick(state, 4);
        if (q == 0) {
            return "related 2";
        }
        if (q == 1) {
            return "backlinks";
        }
        if (q == 2) {
            return "broken";
        }
        return "orphans";
    }
    return "log";
}

// the tree frees only its nodes so the documents are freed here
void freeDocuments(TreeNode* node) {
    if (!node->isFolder) {
        delete node->doc;
        node->doc = nullptr;
        return;
    }
    for (int i = 0; i < node->children.getCount(); i++) {
        freeDocuments(node->children.get(i));
    }
}

// run line is written below and the fuzzer needs it
void runLine(string line, NaryTree& tree, CommitDAG& dag, BPlusTree& index, LinkGraph& links, LinkGraph& embeds, CountingBloom& blockFilter, HashMap<bool>& blockedWords, LGArray<string>& blockedList, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, State& state);

// the fuzzer makes its own fresh structures with the b plus tree order set to 3
// so the documents the user made are never touched
void cmdFuzz(State& outerState, int seed, int count) {
    string fileName = "fuzz_" + numberText(seed) + ".txt";
    ofstream file(fileName.c_str());
    if (!file) {
        cout << "error: cannot write " << fileName << endl;
        return;
    }

    NaryTree tree;
    CommitDAG dag(64);
    BPlusTree index(3);
    LinkGraph links;
    LinkGraph embeds;
    CountingBloom blockFilter(1024, 3);
    HashMap<bool> blockedWords;
    LGArray<string> blockedList;
    HashMap<TreeNode*> pathTable;
    HashMap<TreeNode*> filesById;
    State state(tree.getRoot());

    state.checkOn = true;
    state.fuzzNumber = (unsigned long long)seed;
    state.fuzzFile = &file;
    state.fuzzRunning = true;
    cout.setstate(ios::failbit); // command output is hidden while fuzzing

    int ran = 0;
    while (ran < count && !state.checkFailed && !state.exitRequested) {
        string command = fuzzCommand(tree, dag, state);
        file << command << "\n";
        file.flush(); // the file ends with the command that broke a rule
        runLine(command, tree, dag, index, links, embeds, blockFilter, blockedWords, blockedList, pathTable, filesById, state);
        ran++;
    }

    cout.clear();
    file.close();
    freeDocuments(tree.getRoot());
    freeDocuments(tree.getBin());

    if (state.checkFailed) {
        outerState.checkFailed = true; // the checker already printed what broke
        return;
    }
    cout << "fuzz " << seed << ": " << ran << " commands run, written to " << fileName << endl;
    cout << "invariants: all ok (checked after " << state.checkedCommands << " commands)" << endl;
}


// reading commands
// run line splits a line and checks how many parts it has
// and calls the command function with only what that command needs

void runAs(NaryTree& tree, LinkGraph& embeds, CountingBloom& blockFilter, HashMap<bool>& blockedWords, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, State& state, string parts[], bool quoted[], int n, bool badQuote) {
    if (n < 3) {
        usage("as <author> add|insert|edit|delete|embed ...");
        return;
    }
    if (!needOpenDocument(state)) {
        return;
    }

    string author = parts[1];
    if (!isValidAuthor(author)) {
        cout << "error: invalid author \"" << author << "\"" << endl;
        return;
    }

    string verb = parts[2];
    if (badQuote && (verb == "add" || verb == "insert" || verb == "edit")) {
        cout << "error: text must be inside double quotes" << endl;
        return;
    }

    int number = 0;
    if (verb == "add") {
        if (n != 4) {
            usage("as <author> add \"text\"");
        }
        else if (!quoted[3]) {
            cout << "error: text must be inside double quotes" << endl;
        }
        else {
            asAdd(blockFilter, blockedWords, state, author, parts[3]);
        }
    }
    else if (verb == "insert") {
        if (n != 5 || !readNumber(parts[3], number)) {
            usage("as <author> insert <n> \"text\"");
        }
        else if (!quoted[4]) {
            cout << "error: text must be inside double quotes" << endl;
        }
        else {
            asInsert(blockFilter, blockedWords, state, author, number, parts[4]);
        }
    }
    else if (verb == "edit") {
        if (n != 5 || !readNumber(parts[3], number)) {
            usage("as <author> edit <n> \"text\"");
        }
        else if (!quoted[4]) {
            cout << "error: text must be inside double quotes" << endl;
        }
        else {
            asEdit(blockFilter, blockedWords, state, author, number, parts[4]);
        }
    }
    else if (verb == "delete") {
        if (n != 4 || !readNumber(parts[3], number)) {
            usage("as <author> delete <n>");
        }
        else {
            asDelete(state, number);
        }
    }
    else if (verb == "embed") {
        if (n != 4) {
            usage("as <author> embed <name>");
        }
        else {
            asEmbed(tree, embeds, pathTable, filesById, blockFilter, blockedWords, state, author, parts[3]);
        }
    }
    else {
        cout << "error: unknown command \"" << verb << "\"" << endl;
    }
}

// ls [name|modified|size|ext] [asc|desc]
void runLs(NaryTree& tree, State& state, string parts[], int n) {
    string syntax = "ls [name|modified|size|ext] [asc|desc]";
    if (n > 3) {
        usage(syntax);
        return;
    }

    int key = 0;
    bool descending = false;
    if (n >= 2) {
        if (parts[1] == "name") {
            key = 0;
        }
        else if (parts[1] == "modified") {
            key = 1;
        }
        else if (parts[1] == "size") {
            key = 2;
        }
        else if (parts[1] == "ext") {
            key = 3;
        }
        else {
            usage(syntax);
            return;
        }
    }
    if (n == 3) {
        if (parts[2] == "asc") {
            descending = false;
        }
        else if (parts[2] == "desc") {
            descending = true;
        }
        else {
            usage(syntax);
            return;
        }
    }
    cmdLs(tree, state, key, descending);
}

void runSimilar(NaryTree& tree, CommitDAG& dag, HashMap<TreeNode*>& filesById, State& state, string parts[], int n) {
    int k = 0;
    int threshold = 80;
    bool ok = (n == 2 || n == 3) && readNumber(parts[1], k) && k >= 1;
    if (ok && n == 3) {
        ok = readNumber(parts[2], threshold) && threshold <= 100;
    }
    if (!ok) {
        usage("similar <k> [percent]");
        return;
    }
    cmdSimilar(tree, dag, filesById, state, k, threshold);
}

void runFptest(string parts[], int n) {
    string syntax = "fptest <bloom|counting> <m> <k> <n>";
    int m = 0;
    int k = 0;
    int count = 0;
    if (n != 5 || !readNumber(parts[2], m) || !readNumber(parts[3], k) || !readNumber(parts[4], count)) {
        usage(syntax);
        return;
    }
    if ((parts[1] != "bloom" && parts[1] != "counting") || m < 1 || k < 1 || k > 64) {
        usage(syntax);
        return;
    }
    cmdFptest(parts[1], m, k, count);
}

void cmdCheck(State& state, string mode) {
    if (mode == "on") {
        if (!state.checkOn) {
            state.checkedCommands = 0;
        }
        state.checkOn = true;
        return;
    }
    cout << "invariants: all ok (checked after " << state.checkedCommands << " commands)" << endl;
    state.checkOn = false;
    state.checkedCommands = 0;
}

// runs every line of a script
// each command is printed after its prompt so the output reads like a transcript
// blank lines and lines starting with # are skipped and are not ticks
void runScript(istream& in, NaryTree& tree, CommitDAG& dag, BPlusTree& index, LinkGraph& links, LinkGraph& embeds, CountingBloom& blockFilter, HashMap<bool>& blockedWords, LGArray<string>& blockedList, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, State& state) {
    // merge answers come from this script while it runs
    istream* outerSource = state.answerSource;
    bool outerEcho = state.answerEcho;
    state.answerSource = &in;
    state.answerEcho = true;

    string line;
    while (!state.exitRequested && !state.checkFailed && getline(in, line)) {
        string text = trimText(line);
        if (text == "" || text[0] == '#') {
            continue;
        }
        cout << breadcrumb(tree, state) << " $ " << text << endl;
        runLine(text, tree, dag, index, links, embeds, blockFilter, blockedWords, blockedList, pathTable, filesById, state);
    }

    state.answerSource = outerSource;
    state.answerEcho = outerEcho;
}

void cmdRun(NaryTree& tree, CommitDAG& dag, BPlusTree& index, LinkGraph& links, LinkGraph& embeds, CountingBloom& blockFilter, HashMap<bool>& blockedWords, LGArray<string>& blockedList, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, State& state, string fileName) {
    ifstream file(fileName.c_str());
    if (!file) {
        cout << "error: cannot open " << fileName << endl;
        return;
    }
    runScript(file, tree, dag, index, links, embeds, blockFilter, blockedWords, blockedList, pathTable, filesById, state);
}

// the tick goes up first so the command sees its own time
// run is not a tick so a script gets the same times as the spec transcripts
// then the checker runs if check on was typed
void runLine(string line, NaryTree& tree, CommitDAG& dag, BPlusTree& index, LinkGraph& links, LinkGraph& embeds, CountingBloom& blockFilter, HashMap<bool>& blockedWords, LGArray<string>& blockedList, HashMap<TreeNode*>& pathTable, HashMap<TreeNode*>& filesById, State& state) {
    string parts[MAX_PARTS];
    bool quoted[MAX_PARTS];
    bool badQuote = false;
    int n = splitLine(line, parts, quoted, badQuote);

    if (n == 0 || parts[0] != "run") {
        state.tick++;
    }
    if (n == 0) {
        if (badQuote) {
            cout << "error: text must be inside double quotes" << endl;
        }
        return;
    }

    string cmd = parts[0];
    int number = 0;

    if (badQuote && cmd != "as") {
        cout << "error: text must be inside double quotes" << endl;
    }
    else if (cmd == "pwd") {
        if (n != 1) {
            usage("pwd");
        }
        else {
            cmdPwd(tree, state);
        }
    }
    else if (cmd == "cd") {
        if (n != 2) {
            usage("cd <path>");
        }
        else {
            cmdCd(tree, state, parts[1]);
        }
    }
    else if (cmd == "ls") {
        runLs(tree, state, parts, n);
    }
    else if (cmd == "mkdir") {
        if (n != 2) {
            usage("mkdir <name>");
        }
        else {
            cmdMkdir(tree, pathTable, state, parts[1]);
        }
    }
    else if (cmd == "new") {
        if (n != 2) {
            usage("new <name>");
        }
        else {
            cmdNew(tree, dag, pathTable, filesById, links, embeds, state, parts[1]);
        }
    }
    else if (cmd == "open") {
        if (n != 2) {
            usage("open <name>");
        }
        else {
            cmdOpen(tree, state, parts[1]);
        }
    }
    else if (cmd == "star" || cmd == "unstar") {
        if (n != 2) {
            usage(cmd + " <name>");
        }
        else {
            cmdStar(tree, state, parts[1], cmd == "star");
        }
    }
    else if (cmd == "props") {
        if (n != 2) {
            usage("props <name>");
        }
        else {
            cmdProps(tree, state, parts[1]);
        }
    }
    else if (cmd == "rm") {
        if (n != 2) {
            usage("rm <name>");
        }
        else {
            cmdRm(tree, pathTable, links, embeds, state, parts[1]);
        }
    }
    else if (cmd == "bin") {
        if (n != 1) {
            usage("bin");
        }
        else {
            cmdBin(tree);
        }
    }
    else if (cmd == "restore") {
        if (n != 2 || !readNumber(parts[1], number)) {
            usage("restore <n>");
        }
        else {
            cmdRestore(tree, pathTable, filesById, links, embeds, state, number);
        }
    }
    else if (cmd == "emptybin") {
        if (n != 1) {
            usage("emptybin");
        }
        else {
            cmdEmptyBin(tree, dag, index, filesById);
        }
    }
    else if (cmd == "as") {
        runAs(tree, embeds, blockFilter, blockedWords, pathTable, filesById, state, parts, quoted, n, badQuote);
    }
    else if (cmd == "show") {
        if (n != 1) {
            usage("show");
        }
        else {
            cmdShow(tree, links, pathTable, filesById, blockFilter, blockedWords, state);
        }
    }
    else if (cmd == "authors") {
        if (n != 1) {
            usage("authors");
        }
        else {
            cmdAuthors(state);
        }
    }
    else if (cmd == "save") {
        if (n != 1) {
            usage("save");
        }
        else {
            cmdSave(tree, dag, index, links, embeds, pathTable, filesById, state);
        }
    }
    else if (cmd == "discard") {
        if (n != 1) {
            usage("discard");
        }
        else {
            cmdDiscard(state);
        }
    }
    else if (cmd == "log") {
        if (n != 1) {
            usage("log");
        }
        else {
            cmdLog(state);
        }
    }
    else if (cmd == "view") {
        if (n != 2) {
            usage("view <commit>");
        }
        else {
            cmdView(dag, state, parts[1]);
        }
    }
    else if (cmd == "fork") {
        if (n != 3) {
            usage("fork <doc> <new-name>");
        }
        else {
            cmdFork(tree, dag, index, links, embeds, pathTable, filesById, state, parts[1], parts[2]);
        }
    }
    else if (cmd == "common") {
        if (n != 3) {
            usage("common <doc1> <doc2>");
        }
        else {
            cmdCommon(tree, dag, state, parts[1], parts[2]);
        }
    }
    else if (cmd == "merge") {
        if (n != 4 || parts[2] != "into") {
            usage("merge <incoming> into <current>");
        }
        else {
            cmdMerge(tree, dag, index, links, embeds, pathTable, filesById, blockFilter, blockedWords, state, parts[1], parts[3]);
        }
    }
    else if (cmd == "search") {
        if (n == 1) {
            usage("search <word>");
        }
        else if (n != 2) {
            cout << "error: search takes one word or a prefix ending in *" << endl;
        }
        else {
            cmdSearch(tree, index, filesById, state, parts[1], quoted[1]);
        }
    }
    else if (cmd == "backlinks") {
        if (n != 1) {
            usage("backlinks");
        }
        else {
            cmdBacklinks(tree, links, filesById, state);
        }
    }
    else if (cmd == "related") {
        if (n != 2 || !readNumber(parts[1], number) || number < 1) {
            usage("related <h>");
        }
        else {
            cmdRelated(tree, links, filesById, state, number);
        }
    }
    else if (cmd == "broken") {
        if (n != 1) {
            usage("broken");
        }
        else {
            cmdBroken(tree, links, embeds, filesById, state);
        }
    }
    else if (cmd == "orphans") {
        if (n != 1) {
            usage("orphans");
        }
        else {
            cmdOrphans(tree, links, filesById, state);
        }
    }
    else if (cmd == "similar") {
        runSimilar(tree, dag, filesById, state, parts, n);
    }
    else if (cmd == "block") {
        if (n != 2) {
            usage("block <word>");
        }
        else {
            cmdBlock(blockFilter, blockedWords, blockedList, parts[1]);
        }
    }
    else if (cmd == "unblock") {
        if (n != 2) {
            usage("unblock <word>");
        }
        else {
            cmdUnblock(blockFilter, blockedWords, blockedList, parts[1]);
        }
    }
    else if (cmd == "blocked") {
        if (n != 1) {
            usage("blocked");
        }
        else {
            cmdBlocked(blockedList, state);
        }
    }
    else if (cmd == "fptest") {
        runFptest(parts, n);
    }
    else if (cmd == "check") {
        if (n != 2 || (parts[1] != "on" && parts[1] != "off")) {
            usage("check on|off");
        }
        else {
            cmdCheck(state, parts[1]);
        }
    }
    else if (cmd == "fuzz") {
        int count = 0;
        if (n != 3 || !readNumber(parts[1], number) || !readNumber(parts[2], count)) {
            usage("fuzz <seed> <count>");
        }
        else {
            cmdFuzz(state, number, count);
        }
    }
    else if (cmd == "run") {
        if (n != 2) {
            usage("run <file>");
        }
        else {
            cmdRun(tree, dag, index, links, embeds, blockFilter, blockedWords, blockedList, pathTable, filesById, state, parts[1]);
        }
    }
    else if (cmd == "exit") {
        if (n != 1) {
            usage("exit");
        }
        else {
            state.exitRequested = true;
        }
    }
    else {
        cout << "error: unknown command \"" << cmd << "\"" << endl;
    }

    bool skipCheck = (cmd == "check" || cmd == "exit");
    if (state.checkOn && !skipCheck && !state.checkFailed && !state.exitRequested) {
        state.checkedCommands++;
        runChecks(tree, dag, index, links, embeds, blockFilter, blockedList, pathTable, filesById, state);
    }
}


// main makes every data structure inside its own block
// so they are all freed before the allocation report is printed

int main() {
    trackingOn = true;
    bool failed = false;

    {
        NaryTree tree; // folders files and the recycle bin
        CommitDAG dag(64); // every commit of every document
        BPlusTree index(BPLUS_ORDER); // word to the lines that have it
        LinkGraph links; // [[name]] links
        LinkGraph embeds; // {{embed:name}} embeds
        CountingBloom blockFilter(1024, 3); // first check for blocked words
        HashMap<bool> blockedWords; // the exact blocked words
        LGArray<string> blockedList; // the same words so blocked can list them
        HashMap<TreeNode*> pathTable; // absolute path to a live file or folder
        HashMap<TreeNode*> filesById; // file id to its node even in the bin
        State state(tree.getRoot());

        string line;
        while (!state.exitRequested && !state.checkFailed) {
            cout << breadcrumb(tree, state) << " $ " << flush;
            if (!getline(cin, line)) {
                cout << endl;
                break;
            }
            string text = trimText(line);
            if (text == "" || text[0] == '#') {
                continue;
            }
            runLine(text, tree, dag, index, links, embeds, blockFilter, blockedWords, blockedList, pathTable, filesById, state);
        }

        if (state.checkOn && !state.checkFailed) {
            cout << "invariants: all ok (checked after " << state.checkedCommands << " commands)" << endl;
        }
        failed = state.checkFailed;

        freeDocuments(tree.getRoot());
        freeDocuments(tree.getBin());
    }

    long long live = allocationsMade - allocationsFreed;
    cout << "allocations: " << allocationsMade << " made, " << allocationsFreed << " freed, " << live << " live" << endl;
    if (live != 0) {
        cout << "LEAK: " << live << " live allocations" << endl;
        return 1;
    }
    if (failed) {
        return 1;
    }
    return 0;
}