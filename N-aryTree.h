#pragma once
#include <iostream>
#include <string>
#include <cstring>
using namespace std;

struct TreeNode;

class MyNodeDynamicArray {

private:

    TreeNode** childs;
    int capacity;
    int count;

    // makes the array twice as big
    void grow() {

        int newCapacity = capacity * 2;
        TreeNode** bigger = new TreeNode * [newCapacity];

        for (int i = 0; i < count; i++) {

            bigger[i] = childs[i];

        }

        delete[] childs;
        childs = bigger;
        capacity = newCapacity;

    }

public:

    MyNodeDynamicArray() {

        capacity = 1;
        count = 0;
        childs = new TreeNode * [capacity];

    }

    ~MyNodeDynamicArray() {

        delete[] childs;
        childs = nullptr;
    }

   

    void push(TreeNode* node) {

        if (count == capacity) {

            grow();

        }

        childs[count] = node;
        count++;

    }

    // finds where the node is or returns -1
    int indexOf(TreeNode* node) {

        for (int i = 0; i < count; i++) {

            if (childs[i] == node)
                return i;

        }

        return -1;

    }

    // removes the node and keeps the order of the rest
    bool remove(TreeNode* node) {

        int idx = indexOf(node);
        if (idx == -1)
            return false;

        for (int i = idx; i < count - 1; i++) {

            childs[i] = childs[i + 1];

        }

        count--;
        return true;

    }

    TreeNode* get(int i) { return childs[i]; }
    int getCount() { return count; }

    // forgets every item but keeps the buffer
    void clear() {

        count = 0;

    }

    MyNodeDynamicArray(const MyNodeDynamicArray&) = delete;
    MyNodeDynamicArray& operator=(const MyNodeDynamicArray&) = delete;

};

struct Document; // to avoid circular dependency

struct TreeNode {

    string name; // name, like we do cd document so the name of treenode is document, could also be file.txt, basically they are used for paths
    bool isFolder;
    TreeNode* parent;  // to keep track of the path
    MyNodeDynamicArray children;

    // only for files
    int fileID;
    bool starred;
    int lastModified;
    Document* doc;

    // only while in the bin
    int binNumber;
    string originalParentPath;
    string originalName;

    TreeNode(string n, bool folder) {

        name = n;
        isFolder = folder;
        parent = nullptr;
        fileID = 0;
        starred = false;
        lastModified = 0;
        doc = nullptr;
        binNumber = 0;

    }

};

class NaryTree {

private:

    TreeNode* root; // the initial path, like C:/ etc, stores the whole of it
    TreeNode* recycleBin;  // a separate recycle bin path where evrything related is stored

public:

    NaryTree() {

        root = new TreeNode("root", true);
        recycleBin = new TreeNode("bin", true);

    }

    // builds the absolute path by walking up the parents
       // for an item inside the bin this gives its path inside the bin
    string getPath(TreeNode* node) {

        if (node == root) {

            return "/";

        }

        string path = "";
        TreeNode* cur = node;

        while (cur != nullptr && cur != root && cur != recycleBin) {

            path = "/" + cur->name + path;
            cur = cur->parent;

        }

        return path;

    }

    void attach(TreeNode* parent, TreeNode* child) {

        parent->children.push(child);
        child->parent = parent;

    }

    // unlinks a node from its parent and keeps the sibling order
    void detach(TreeNode* node) {

        if (node->parent != nullptr) {

            node->parent->children.remove(node);

        }

        node->parent = nullptr;

    }


    // finding and creating

    // looks for a child with this exact name and is case sensitive
    TreeNode* findChild(TreeNode* folder, string name) {

        if (folder == nullptr || !folder->isFolder) {

            return nullptr;

        }
        for (int i = 0; i < folder->children.getCount(); i++) {

            TreeNode* child = folder->children.get(i);
            if (child->name == name) {

                return child;

            }

        }

        return nullptr;

    }

    // makes a new folder and returns nullptr if the name is taken
    
    TreeNode* createFolder(TreeNode* parent, string name) {

        if (findChild(parent, name) != nullptr) {

            return nullptr;

        }

        TreeNode* folder = new TreeNode(name, true);
        attach(parent, folder);
        return folder;


    }

    // moves a file or folder with everything in it into the bin
    // remembers where it came from so restore can put it back

    bool moveToBin(TreeNode* badNode, int binNumber) {

        if (badNode == root || badNode == recycleBin || badNode->parent == nullptr) {

            return false;

        }

        badNode->originalParentPath = getPath(badNode->parent);
        badNode->originalName = badNode->name;
        badNode->binNumber = binNumber;
        detach(badNode);
        attach(recycleBin, badNode);
        return true;

    }
   

    TreeNode* getRoot() { return root; }
    TreeNode* getBin() { return recycleBin; }


    // counts the files under a node
// a file is one document and a folder adds up what is inside it
    int countDocuments(TreeNode* node) {

        if (!node->isFolder) {

            return 1;

        }
        int total = 0;

        for (int i = 0; i < node->children.getCount(); i++) {

            total += countDocuments(node->children.get(i)); // we are doing this recursively as a children could be a folder itself with multiple files

        }

        return total;

    }

    bool isNameChar(char c) {

        if (c >= 'a' && c <= 'z') return true;
        if (c >= 'A' && c <= 'Z') return true;
        if (c >= '0' && c <= '9') return true;
        if (c == '.' || c == '_' || c == '-') return true;
        return false;

    }

    bool isValidName(string mys) {

        // first we check the length of the string, to ensure it is between 1-32

        if (mys == "\0") { return false; } // as this is a empty string

        int count = 0;

        string temp = mys;
        int i = 0;
        while (temp[i]!='\0') {
            i++;
            count++;
        }

        if (!(count >= 1 && count <= 32)) { return false; }

        for (int i = 0; i < count; i++) {

            if (!isNameChar(mys[i])) {

                return false;

            }

        }


        return true;
    }


    TreeNode* createFile(TreeNode* parent, string filename, int fileId, int tick) {

        if (findChild(parent, filename) != nullptr) {

            return nullptr;

        }

        TreeNode* myNewFile = new TreeNode(filename, false);
        myNewFile->fileID = fileId;
        myNewFile->lastModified = tick;
        attach(parent, myNewFile);
        return myNewFile;

    }

    // deletes a node and everything below it
    // children go first so we never lose their pointers
    // thats why its post order. lets say there is a folder containing files
    // so according to postorder, first the files will be deleted and then the folder would be deleted
    void freeSubtree(TreeNode* node) {

        if (node == nullptr) {

            return;

        }

        for (int i = 0; i < node->children.getCount(); i++) {

            freeSubtree(node->children.get(i));

        }

        delete node;

    }

    // deletes everything in the bin for good
   // returns how many documents were freed
    int emptyBin() {

        int freedDocs = 0;

        for (int i = 0; i < recycleBin->children.getCount(); i++) {

            TreeNode* item = recycleBin->children.get(i);
            freedDocs += countDocuments(item);
            freeSubtree(item);

        }

        recycleBin->children.clear();
        return freedDocs;

    }

    string getExtension(TreeNode* myitem) {

        if (myitem->isFolder) {

            return ""; // return empty string as this is a folder

        }

        string myname = myitem->name;

        // following the requirement of the project, the extension is the text after the LAST dot

        string returnans = "";

        int i = 0;
        int target_idx = -1;

        while (myname[i] != '\0') {

            if (myname[i] == '.') {
                target_idx = i;
            }
            i++;
        }
        

        if (target_idx == -1) { return ""; }

        for (int i = target_idx; myname[i] != '\0'; i++) {

            returnans += myname[i];

        }

        return returnans;

    }

    // puts _restored before the last dot
    // draft.txt gives draft_restored.txt and README gives README_restored
    // used for restore command
    string makeRestoredName(string name) {

        int dot = -1;

        for (int i = 0; i < (int)name.length(); i++) {

            if (name[i] == '.') {

                dot = i;

            }

        }

        if (dot == -1) {

            return name + "_restored";

        }

        return name.substr(0, dot) + "_restored" + name.substr(dot);

    }


    // suppose u do cd filename/foldername, or mikdir
    // so then u had typed string, but we the node where this path is in order to do further operations
    // so thats why we have used this function

    // / at the front means that we are starting from the root
    // and if not at front, then we are starting from wherever we are currently right now
    // .. means to go up
   
    // turns a path into a node or nullptr if it does not exist
    // a path starting with / begins at root and others begin at start
    TreeNode* resolvePath(TreeNode* start, string path) {

        if (path == "") {

            return nullptr;

        }

        // pick where to begin
        TreeNode* cur = start;

        if (path[0] == '/') {

            cur = root; // it means to start at the root as there is a / at the start

        }

        // add a / at the end so the last piece is handled like the others
        path = path + "/";

        string piece = "";

        for (int i = 0; i < (int)path.length(); i++) {

            if (path[i] != '/') {

                piece += path[i]; // keep building the current piece
                continue;

            }

            // a / means the piece is complete
            if (piece == "") {

                continue; // skip empty pieces like the first / of an absolute path

            }

            if (piece == "..") {

                cur = cur->parent; // go up one folder

            }
            else {

                cur = findChild(cur, piece); // go into the child with this name

            }

            if (cur == nullptr) {

                return nullptr; // something on the way does not exist

            }

            piece = ""; // start the next piece

        }

        return cur;

    }

    TreeNode* findmyBin(int binNumber) {

        for (int i = 0; i < recycleBin->children.getCount(); i++) {

            if (recycleBin->children.get(i)->binNumber == binNumber) {
                return recycleBin->children.get(i);
            }
        }
        return nullptr;
    }

    // if the orginal folder is deleted, then restore at the root, that is at the /
    // first we find the item through findmybin function and then proceed with the attaching
    // puts a bin item back into its old folder or into root if the folder is gone
    // adds _restored to the name until it is free
    TreeNode* restore(TreeNode* item) {

        // step 1 find the folder to go back to
        TreeNode* folder = resolvePath(root, item->originalParentPath);

        if (folder == nullptr || !folder->isFolder) {

            folder = root; // the old folder is gone so use root

        }

        // step 2 find a name that is not taken in that folder
        string name = item->originalName;

        // like if hi.txt is now here again whilst the original hi.txt was deleted, then add hi_restored.txt. and similarly
        // if hi_restored.txt also exists then make hi_restored_restored.txt
        while (findChild(folder, name) != nullptr) {

            name = makeRestoredName(name);

        }

        // step 3 move it out of the bin and into the folder
        detach(item);
        item->name = name;
        item->binNumber = 0;
        attach(folder, item);

        return item;

    }


    ~NaryTree() {

        freeSubtree(root);
        freeSubtree(recycleBin);

    }

};