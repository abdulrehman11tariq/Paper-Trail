#pragma once
#include <string>
#include "RingQueue.h"   // for BFS
#include "Stack.h"       // for DFS
using namespace std;

// ---------------------------------------------------------------------------
// LinkGraph: one class used TWICE in the engine
//     LinkGraph links;    // [[name]]          (Section 5.8)
//     LinkGraph embeds;   // {{embed:name}}    (Section 5.9, same structure)
//
// One vertex per live document, identified by its FileID.
// ---------------------------------------------------------------------------


// templatized dynarray double when full, no copy / assignment, no shrink(only for link graphs)
template <typename T>
class LGArray {

private:

    T* arr;
    int cap; 
    int count;      //idx

    void grow() {

        int newCap = cap * 2;
        T* newarr = new T[newCap];

        for (int i = 0; i < count; i++)            newarr[i] = arr[i];
        

        delete[] arr;
        arr = newarr;
        cap = newCap;

    }

public:

    LGArray() : arr(new T[2]), cap(2), count(0) {}

    ~LGArray() {
        delete[] arr;
        arr = nullptr;
    }

    LGArray(const LGArray&) = delete;
    LGArray& operator=(const LGArray&) = delete;

    void push(const T& v) {

        if (count == cap) grow();

        arr[count] = v;
        count++;

    }

    T& get(int i) { 
        return arr[i];
    }

    const T& get(int i) const {
        return arr[i];

    }

    int size() const { 
        return count;
    }

	int capacity() const {
		return cap;
	}

    // removes item i and keeps the order of the rest
    void removeAt(int i) {

        for (int j = i; j < count - 1; j++) {

            arr[j] = arr[j + 1];
        }

        count--;

    }

    void clear() { 
        count = 0;
    }

};


struct Edge {

    int other;    // FileID at the other end
    int count;    // no of times the link appears in saved text (>= 1)

    Edge() : other(0), count(0) {
    }

};

struct Unresolved {

	string path;  // ABSOLUTE path of the missing target...(used as the key in the path table)
    int count;

    Unresolved() : count(0) {
    }

};

struct Vertex {

    LGArray<Edge> out;
    LGArray<Edge> in;
    LGArray<Unresolved> unresolved;

    // scratch space for BFS / DFS (stamp avoids clearing arrays every traversal)
    int stamp;
    int dist;
    int parent;

    Vertex() : stamp(0), dist(0), parent(-1) {}

};


class LinkGraph {

private:

    Vertex** verts;      // verts[fileID] is the vertex, or nullptr if not live
    int cap;             // size of verts
    int stampCounter;    // grows by one per traversal
    LGArray<int> cyclePath;


    // verts size double when needed
    void ensure(int id) {

        if (id < cap) return;

        int newCap = cap;

        while (newCap <= id) newCap *= 2;

        Vertex** bigger = new Vertex * [newCap];

        for (int i = 0; i < cap; i++) bigger[i] = verts[i];

        for (int i = cap; i < newCap; i++) bigger[i] = nullptr;

        delete[] verts;
        
        verts = bigger;
        cap = newCap;

    }

    // return idx of the other edge from id
    int findEdge(const LGArray<Edge>& list, int other) const {

        for (int i = 0; i < list.size(); i++) {

            if (list.get(i).other == other) return i;
        
        }

        return -1;

    }

    // adds delta to the edge to other
    void bump(LGArray<Edge>& list, int other, int delta) {

        int idx = findEdge(list, other);

        if (idx == -1) {

            //creating new edge if doesn t exist
            Edge e;
        
            e.other = other;        //id
            e.count = delta;

            list.push(e);
        
        }
        else {

            list.get(idx).count += delta;
        
        }

    }

    // drop one edge (disaaper when 0)
    void dropOne(LGArray<Edge>& list, int other) {

        int idx = findEdge(list, other);

		// if the edge does not exist, do nothing
        if (idx == -1) return;

        list.get(idx).count--;
        
        if (list.get(idx).count <= 0) list.removeAt(idx);

    }


    // removes an edge completely when vertex is removed
    void eraseEdge(LGArray<Edge>& list, int other) {

        int idx = findEdge(list, other);

        if (idx != -1) list.removeAt(idx);

    }

    // returnig idx of entry
    int findUnresolved(const Vertex* v, const string& path) const {

        for (int i = 0; i < v->unresolved.size(); i++) {

            if (v->unresolved.get(i).path == path) return i;
        
        }
        
        return -1;

    }

    //add delta

    void addUnresolved(Vertex* v, const string& path, int delta) {

        int idx = findUnresolved(v, path);

        if (idx == -1) {

            Unresolved u;
            
            u.path = path;
            u.count = delta;
        
            v->unresolved.push(u);
        
        }
        
        else {
        
            v->unresolved.get(idx).count += delta;
        }

    }

    // creates (or strengthens) the edge src -> dst, in BOTH adjacency lists
    void addEdge(int src, int dst, int delta) {

        bump(verts[src]->out, dst, delta);
        bump(verts[dst]->in, src, delta);

    }

public:

    LinkGraph() {

        cap = 64;
        stampCounter = 0;
        verts = new Vertex * [cap]();

        for (int i = 0; i < cap; i++) verts[i] = nullptr;

    }

    ~LinkGraph() {

        for (int i = 0; i < cap; i++) delete verts[i];

        delete[] verts;

        verts = nullptr;

    }

    LinkGraph(const LinkGraph&) = delete;
    LinkGraph& operator=(const LinkGraph&) = delete;


    
    bool hasVertex(int id) const {

        bool b = id >= 0 && id < cap && verts[id] != nullptr;
        return b;

    }

    
    int idLimit() const { 
        return cap;
    }

    void addVertex(int id) {

        ensure(id);

        if (verts[id] == nullptr) v
            erts[id] = new Vertex();

    }

    // a document goes to the bin: its edges vanish from its neighbours' lists,
    // and links that pointed AT it become unresolved (kept under absPath).
    // restore later = addVertex + re-add its saved links + heal(absPath, id)
    void removeVertex(int id, const string& absPath) {

        if (!hasVertex(id)) return;
        Vertex* v = verts[id];

        // its outgoing edges disappear from the targets' backlinks
        for (int i = 0; i < v->out.size(); i++) {
            int target = v->out.get(i).other;
            if (target != id) eraseEdge(verts[target]->in, id);
        }

        // sources that linked to it now have an unresolved link instead
        for (int i = 0; i < v->in.size(); i++) {
            int src = v->in.get(i).other;
            if (src == id) continue;
            eraseEdge(verts[src]->out, id);
            addUnresolved(verts[src], absPath, v->in.get(i).count);
        }

        delete v;
        verts[id] = nullptr;

    }

    // fork: newId gets a copy of src's OUTGOING edges and unresolved list.
    // (Incoming edges are not copied, nobody linked to the new name yet.)
    void forkVertex(int srcId, int newId) {

        if (!hasVertex(srcId)) return;
        addVertex(newId);

        Vertex* s = verts[srcId];

        for (int i = 0; i < s->out.size(); i++) {
            addEdge(newId, s->out.get(i).other, s->out.get(i).count);
        }

        for (int i = 0; i < s->unresolved.size(); i++) {
            addUnresolved(verts[newId], s->unresolved.get(i).path, s->unresolved.get(i).count);
        }

    }


    // ------------------------------------------------------------------
    // keeping edges current (called from save / merge for each saved op)
    // ------------------------------------------------------------------

    // One [[...]] (or {{embed:...}}) token appeared in saved text of src.
    // dst = FileID it resolved to through the path table, or -1 if not found.
    // absPath = absolute path of the target (used when unresolved).
    void addRef(int src, int dst, const string& absPath) {

        if (!hasVertex(src)) return;

        if (dst >= 0 && hasVertex(dst)) addEdge(src, dst, 1);
        else addUnresolved(verts[src], absPath, 1);

    }

    // One token disappeared from saved text of src (same arguments as addRef).
    void removeRef(int src, int dst, const string& absPath) {

        if (!hasVertex(src)) return;

        if (dst >= 0 && hasVertex(dst) && findEdge(verts[src]->out, dst) != -1) {
            dropOne(verts[src]->out, dst);
            dropOne(verts[dst]->in, src);
            return;
        }

        int idx = findUnresolved(verts[src], absPath);
        if (idx != -1) {
            verts[src]->unresolved.get(idx).count--;
            if (verts[src]->unresolved.get(idx).count <= 0) verts[src]->unresolved.removeAt(idx);
        }

    }

    // healing: a document with this absolute path now exists (created, forked,
    // restored). Every unresolved entry for that path becomes a real edge.
    void heal(const string& absPath, int newId) {

        if (!hasVertex(newId)) return;

        for (int src = 0; src < cap; src++) {

            if (verts[src] == nullptr) continue;
            Vertex* v = verts[src];

            int i = 0;
            while (i < v->unresolved.size()) {

                if (v->unresolved.get(i).path == absPath) {
                    int c = v->unresolved.get(i).count;
                    v->unresolved.removeAt(i);       // do not advance i
                    addEdge(src, newId, c);
                }
                else {
                    i++;
                }

            }

        }

    }


    // ------------------------------------------------------------------
    // simple queries
    // ------------------------------------------------------------------

    // backlinks: walk the incoming list of the current document
    int inCount(int id) const { return hasVertex(id) ? verts[id]->in.size() : 0; }
    int inAt(int id, int i) const { return verts[id]->in.get(i).other; }

    int outCount(int id) const { return hasVertex(id) ? verts[id]->out.size() : 0; }
    int outAt(int id, int i) const { return verts[id]->out.get(i).other; }

    int edgeCount(int src, int dst) const {

        if (!hasVertex(src)) return 0;
        int idx = findEdge(verts[src]->out, dst);
        return idx == -1 ? 0 : verts[src]->out.get(idx).count;

    }

    // for "broken": print  <name> -> <path> (link)  or  (embed)
    int unresolvedCount(int id) const { return hasVertex(id) ? verts[id]->unresolved.size() : 0; }
    const string& unresolvedPath(int id, int i) const { return verts[id]->unresolved.get(i).path; }

    // orphans: live documents with no incoming edge, in FileID order
    void orphans(LGArray<int>& result) const {

        for (int id = 0; id < cap; id++) {
            if (verts[id] != nullptr && verts[id]->in.size() == 0) result.push(id);
        }

    }


    // ------------------------------------------------------------------
    // related <h>: BFS along outgoing edges with a ring queue. O(V + E)
    // ids[i] / dists[i] are filled in BFS order (the start document is not listed)
    // ------------------------------------------------------------------
    void related(int start, int h, LGArray<int>& ids, LGArray<int>& dists) {

        if (!hasVertex(start) || h <= 0) return;

        stampCounter++;
        verts[start]->stamp = stampCounter;
        verts[start]->dist = 0;

        RingQueue<int> q;
        q.push(start);

        while (!q.empty()) {

            int u = q.pop();
            if (verts[u]->dist >= h) continue;       // do not go deeper than h

            for (int i = 0; i < verts[u]->out.size(); i++) {

                int w = verts[u]->out.get(i).other;
                if (verts[w]->stamp == stampCounter) continue;   // already visited

                verts[w]->stamp = stampCounter;
                verts[w]->dist = verts[u]->dist + 1;

                ids.push(w);
                dists.push(verts[w]->dist);
                q.push(w);

            }

        }

    }


    // ------------------------------------------------------------------
    // embed cycle check (use on the EMBED graph). O(V + E)
    // true if adding the edge u -> v would make a cycle, i.e. u is
    // reachable from v (or u == v). Iterative DFS with an explicit stack.
    // On true, cyclePathAt() gives  v ... u v  (e.g. menu starters sauces menu)
    // ------------------------------------------------------------------
    bool wouldCreateCycle(int u, int v) {

        cyclePath.clear();
        if (!hasVertex(u) || !hasVertex(v)) return false;

        if (u == v) {
            cyclePath.push(u);
            cyclePath.push(u);
            return true;
        }

        stampCounter++;
        MyStack st(16);

        verts[v]->stamp = stampCounter;
        verts[v]->parent = -1;
        st.push(v);

        while (!st.isEmpty()) {

            int x = st.peek();
            st.pop();

            for (int i = 0; i < verts[x]->out.size(); i++) {

                int w = verts[x]->out.get(i).other;
                if (verts[w]->stamp == stampCounter) continue;

                verts[w]->stamp = stampCounter;
                verts[w]->parent = x;

                if (w == u) {
                    buildCyclePath(u, v);
                    return true;
                }

                st.push(w);

            }

        }

        return false;

    }

    int cyclePathSize() const { return cyclePath.size(); }
    int cyclePathAt(int i) const { return cyclePath.get(i); }


    // ------------------------------------------------------------------
    // for the invariant checker
    // ------------------------------------------------------------------

    // every outgoing edge has a matching incoming edge with the same count
    // and the other way round, and no count is below 1
    bool mirrorOk() const {

        for (int a = 0; a < cap; a++) {

            if (verts[a] == nullptr) continue;

            for (int i = 0; i < verts[a]->out.size(); i++) {
                const Edge& e = verts[a]->out.get(i);
                if (e.count < 1 || !hasVertex(e.other)) return false;
                int j = findEdge(verts[e.other]->in, a);
                if (j == -1 || verts[e.other]->in.get(j).count != e.count) return false;
            }

            for (int i = 0; i < verts[a]->in.size(); i++) {
                const Edge& e = verts[a]->in.get(i);
                if (e.count < 1 || !hasVertex(e.other)) return false;
                int j = findEdge(verts[e.other]->out, a);
                if (j == -1 || verts[e.other]->out.get(j).count != e.count) return false;
            }

        }

        return true;

    }

    // same vertices, same edges with same counts, same unresolved entries
    // (edge ORDER is ignored: a graph rebuilt from scratch may order differently)
    bool sameAs(const LinkGraph& o) const {

        int limit = cap > o.cap ? cap : o.cap;

        for (int id = 0; id < limit; id++) {

            if (hasVertex(id) != o.hasVertex(id)) return false;
            if (!hasVertex(id)) continue;

            const Vertex* a = verts[id];
            const Vertex* b = o.verts[id];

            if (a->out.size() != b->out.size()) return false;
            if (a->in.size() != b->in.size()) return false;
            if (a->unresolved.size() != b->unresolved.size()) return false;

            for (int i = 0; i < a->out.size(); i++) {
                if (o.edgeCount(id, a->out.get(i).other) != a->out.get(i).count) return false;
            }

            for (int i = 0; i < a->unresolved.size(); i++) {
                int j = o.findUnresolved(b, a->unresolved.get(i).path);
                if (j == -1 || b->unresolved.get(j).count != a->unresolved.get(i).count) return false;
            }

        }

        return true;

    }

private:

    // walks the parent pointers from u back to v, then stores v ... u v
    void buildCyclePath(int u, int v) {

        LGArray<int> backwards;
        int cur = u;

        while (cur != -1) {
            backwards.push(cur);
            cur = verts[cur]->parent;
        }

        for (int i = backwards.size() - 1; i >= 0; i--) {
            cyclePath.push(backwards.get(i));
        }
        cyclePath.push(v);     // close the cycle

    }

};


// ---------------------------------------------------------------------------
// RefScanner: finds [[...]] and {{embed:...}} in a line of text.
// Used on the OLD and NEW text of each saved op to see which links appeared
// or disappeared. Repeats are kept ("[[a.txt]] [[a.txt]]" gives 2 tokens),
// which is exactly what the edge count needs.
// ---------------------------------------------------------------------------
struct RefScanner {

    static bool isNameChar(char c) {

        if (c >= 'a' && c <= 'z') return true;
        if (c >= 'A' && c <= 'Z') return true;
        if (c >= '0' && c <= '9') return true;
        return c == '.' || c == '_' || c == '-';

    }

    // a reference is a plain name (1..32 chars) or an absolute path (/a/b.txt).
    // "my notes", "../x.txt", "a/b.txt" are NOT references.
    static bool validRef(const string& s) {

        int n = (int)s.length();
        if (n == 0) return false;

        bool hasSlash = false;
        for (int i = 0; i < n; i++) {
            if (s[i] == '/') hasSlash = true;
            else if (!isNameChar(s[i])) return false;
        }

        if (!hasSlash) return n <= 32;

        if (s[0] != '/' || s[n - 1] == '/') return false;

        int run = 0;                         // length of the current segment
        for (int i = 1; i < n; i++) {
            if (s[i] == '/') {
                if (run == 0 || run > 32) return false;   // "//" or long name
                run = 0;
            }
            else run++;
        }
        return run >= 1 && run <= 32;

    }

    // generic scanner: finds open ... close pairs, keeps the valid inside parts
    static void scan(const string& text, const string& open, const string& close, LGArray<string>& out) {

        int n = (int)text.length();
        int o = (int)open.length();
        int c = (int)close.length();
        int i = 0;

        while (i + o <= n) {

            if (text.compare(i, o, open) != 0) { i++; continue; }

            int start = i + o;
            int end = -1;

            for (int j = start; j + c <= n; j++) {
                if (text.compare(j, c, close) == 0) { end = j; break; }
            }

            if (end == -1) return;           // no closing bracket anywhere

            string inside = text.substr(start, end - start);

            if (validRef(inside)) {
                out.push(inside);
                i = end + c;                 // continue after this reference
            }
            else {
                i = i + 1;                   // plain text, keep looking
            }

        }

    }

    static void scanLinks(const string& text, LGArray<string>& out) { scan(text, "[[", "]]", out); }
    static void scanEmbeds(const string& text, LGArray<string>& out) { scan(text, "{{embed:", "}}", out); }

    // turns a reference written in a document into the absolute path used as
    // the path-table key. folderPath is the folder of the document that contains it.
    static string toAbsolute(const string& ref, const string& folderPath) {

        if (ref[0] == '/') return ref;
        if (folderPath == "/") return "/" + ref;
        return folderPath + "/" + ref;

    }

};