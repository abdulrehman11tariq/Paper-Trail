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

        // For each outgoing edge, erase this document from the target's in list
        for (int i = 0; i < v->out.size(); i++) {
        
            int target = v->out.get(i).other;
            
            if (target != id) eraseEdge(verts[target]->in, id);
        
        }

        // sources that linked to it now have an unresolved link instead... (incoming are now unresolved)
        for (int i = 0; i < v->in.size(); i++) {
            
            int src = v->in.get(i).other;
            if (src == id) continue;
            
            eraseEdge(verts[src]->out, id);
            addUnresolved(verts[src], absPath, v->in.get(i).count);
        
        }

        delete v;
        verts[id] = nullptr;

    }

    // fork: newId gets a copy of src's OUTGOING edges and unresolved list
    //// (Incoming edges are not copied, nobody linked to the new name yet)
    void forkVertex(int srcId, int newId) {

        if (!hasVertex(srcId)) return;
        else 
        addVertex(newId);

        Vertex* s = verts[srcId];

        for (int i = 0; i < s->out.size(); i++) {
            addEdge(newId, s->out.get(i).other, s->out.get(i).count);
        }

        for (int i = 0; i < s->unresolved.size(); i++) {
            addUnresolved(verts[newId], s->unresolved.get(i).path, s->unresolved.get(i).count);
        }

    }


   void addRef(int src, int dst, const string& absPath) {

        if (!hasVertex(src)) return;

		// id dst a doc add edge else unresolved
        else if (dst >= 0 && hasVertex(dst)) addEdge(src, dst, 1);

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

    // when doc restored, resolve unresolved links that point to it(abs path)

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

    int inCount(int id) const { 
		bool b = hasVertex(id);
		if (!b) return 0;

		return verts[id]->in.size();
    }


    int inAt(int id, int i) const { 
        return verts[id]->in.get(i).other;
    }


    int outCount(int id) const { 
		bool b = hasVertex(id);

		if (!b) return 0;

        else 
			return verts[id]->out.size();
    }

    int outAt(int id, int i) const {

        return verts[id]->out.get(i).other;
    }


    int edgeCount(int src, int dst) const {

        if (!hasVertex(src)) return 0;

        int idx = findEdge(verts[src]->out, dst);
        
		if (idx == -1) return 0;

        else 
			return verts[src]->out.get(idx).count;

    }

    // for "broken": print  <name> -> <path> (link)  or  (embed)
    int unresolvedCount(int id) const { 
	
        bool b = hasVertex(id);
		if (!b) return 0;
        
        return verts[id]->unresolved.size();
    }

    const string& unresolvedPath(int id, int i) const { 
        return verts[id]->unresolved.get(i).path;
    }

    // orphans: live documents with no incoming edge, in FileID order
    void orphans(LGArray<int>& result) const {

        for (int id = 0; id < cap; id++) {

            if (verts[id] != nullptr && verts[id]->in.size() == 0)
                result.push(id);
        
        }

    }


    //---------------------------------------------------------------------------------------
    //resumeee roti breakkkkkk 