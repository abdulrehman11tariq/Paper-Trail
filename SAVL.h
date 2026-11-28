#pragma once
#include <string>
#include <cstdint>
using namespace std;

// SAVL_Node: one line of a document

struct SAVL_Node {

	uint64_t lineID;        // unique global LineID, identity only (never compared), allowed by the project aswell
	string line_text;       // 0 to 200 characters
	string author;          // who last inserted or edited this line
	SAVL_Node* left_child;
	SAVL_Node* right_child;
	SAVL_Node* parent;

	int height;             // leaf = 1, null = 0
	int subtree_size;       // nodes in this subtree, including itself
	char Pos;               // 'L' = left child of parent, 'R' = right child, '0' = root

	SAVL_Node(uint64_t id = 0, const string& text = "", const string& auth = "", SAVL_Node* P = 0) {
		lineID = id;
		line_text = text;
		author = auth;
		height = subtree_size = 1;
		left_child = right_child = 0;
		parent = P;
		Pos = '0';
	}

	SAVL_Node* Leftmost() {
		SAVL_Node* T = this;
		while (T->left_child) T = T->left_child;
		return T;
	}

	SAVL_Node* Rightmost() {
		SAVL_Node* T = this;
		while (T->right_child) T = T->right_child;
		return T;
	}
};


// Helpers 
 int H(SAVL_Node* N) { return N ? N->height : 0; }
 int S(SAVL_Node* N) { return N ? N->subtree_size : 0; }
 int BF(SAVL_Node* N) { return H(N->left_child) - H(N->right_child); }

// recompute N's height and size from its children
 void Update(SAVL_Node* N) {
	int hl = H(N->left_child), hr = H(N->right_child);
	N->height = 1 + (hl > hr ? hl : hr);
	N->subtree_size = 1 + S(N->left_child) + S(N->right_child);
}

// attach C under P; keeps child pointer, parent pointer and Pos in sync
 void SetLeft(SAVL_Node* P, SAVL_Node* C) {
	P->left_child = C;
	if (C) { C->parent = P; C->Pos = 'L'; }
}
 void SetRight(SAVL_Node* P, SAVL_Node* C) {
	P->right_child = C;
	if (C) { C->parent = P; C->Pos = 'R'; }
}

// =====================================================================
// Rotations. X is the SLOT holding the subtree's top node (Root, or a
// parent's left_child / right_child), so writing X re-links the parent.
// =====================================================================

// rotate right: the left child comes up (fixes a left-left lean)
 void RR(SAVL_Node*& X) {
	SAVL_Node* T = X;                 // old top, goes down
	SAVL_Node* Up = T->left_child;    // new top
	SAVL_Node* Ins = Up->right_child; // middle subtree, changes sides

	Up->parent = T->parent;           // new top takes old top's place
	Up->Pos = T->Pos;
	SetLeft(T, Ins);
	SetRight(Up, T);
	X = Up;

	Update(T);                        // lower node first, then upper
	Update(Up);
}

// rotate left: the right child comes up (fixes a right-right lean)
 void LL(SAVL_Node*& X) {
	SAVL_Node* T = X;
	SAVL_Node* Up = T->right_child;
	SAVL_Node* Ins = Up->left_child;

	Up->parent = T->parent;
	Up->Pos = T->Pos;
	SetRight(T, Ins);
	SetLeft(Up, T);
	X = Up;

	Update(T);
	Update(Up);
}

 void RL(SAVL_Node*& X) { RR(X->right_child); LL(X); } // right-left lean
 void LR(SAVL_Node*& X) { LL(X->left_child); RR(X); }  // left-right lean

// =====================================================================
// SAVL: order-statistic AVL tree, in-order sequence = line order
// =====================================================================
struct SAVL {

	SAVL_Node* Root;

	SAVL() { Root = 0; }
	~SAVL() { Destroy(Root); }

	// deep copy: same LineIDs, separate nodes (fork, merge working copy)
	SAVL(const SAVL& Other) { Root = Copy(Other.Root, 0); }
	SAVL& operator=(const SAVL& Other) {
		if (this != &Other) {
			Destroy(Root);
			Root = Copy(Other.Root, 0);
		}
		return *this;
	}

	//  basics
	int count() { return S(Root); }
	bool empty() { return Root == 0; }
	SAVL_Node* first() { return Root ? Root->Leftmost() : 0; }
	SAVL_Node* last() { return Root ? Root->Rightmost() : 0; }

	// the pointer that holds N: Root, or one of its parent's child pointers
	SAVL_Node*& Slot(SAVL_Node* N) {
		if (N->Pos == 'L') return N->parent->left_child;
		if (N->Pos == 'R') return N->parent->right_child;
		return Root;
	}

	// put New where Old was (New may be null)
	void Replace(SAVL_Node* Old, SAVL_Node* New) {
		Slot(Old) = New;
		if (New) {
			New->parent = Old->parent;
			New->Pos = Old->Pos;
		}
	}

	// balance
	void Rebalance(SAVL_Node* N) {
		int b = BF(N);
		if (b > 1) {                                   // left-heavy
			if (BF(N->left_child) >= 0) RR(Slot(N));
			else LR(Slot(N));
		}
		else if (b < -1) {                             // right-heavy
			if (BF(N->right_child) <= 0) LL(Slot(N));
			else RL(Slot(N));
		}
	}

	// walk from N to the root: update every ancestor, rotate where needed
	void FixUp(SAVL_Node* N) {
		while (N) {
			Update(N);
			SAVL_Node* P = N->parent;   // save before a rotation moves N down
			Rebalance(N);
			N = P;
		}
	}

	//  rank / select
	// line number of k: walk UP, adding left blocks we pass from the right
	int rank(SAVL_Node* k) {
		int r = S(k->left_child) + 1;
		while (k->parent) {
			char T = k->Pos;
			k = k->parent;
			r += (T == 'R') ? (S(k->left_child) + 1) : 0;
		}
		return r;
	}

	// node at line k (1-based), walk DOWN using left sizes; 0 if out of range
	SAVL_Node* select(int k) {
		if (k < 1 || k > count()) return 0;
		SAVL_Node* T = Root;
		while (T) {
			int L = S(T->left_child);
			if (k <= L) {
				T = T->left_child;
			}
			else if (k > L + 1) {
				k -= L + 1;
				T = T->right_child;
			}
			else {
				break;
			}
		}
		return T;
	}

	// insert
	// new line directly after Anchor; Anchor = 0 puts it at the top
	SAVL_Node* insert(SAVL_Node* Anchor, uint64_t id, const string& text, const string& author) {
		SAVL_Node* N = new SAVL_Node(id, text, author);

		if (!Root) {
			Root = N;
			return N;
		}

		SAVL_Node* P;
		if (!Anchor) {                       // top: left of the first line
			P = Root->Leftmost();
			SetLeft(P, N);
		}
		else if (!Anchor->right_child) {     // right child of the anchor
			P = Anchor;
			SetRight(P, N);
		}
		else {                               // left child of the anchor's successor
			P = Anchor->right_child->Leftmost();
			SetLeft(P, N);
		}

		FixUp(P);
		return N;
	}


	SAVL_Node* add(uint64_t id, const string& text, const string& author) {
		return insert(last(), id, text, author);
	}


	void erase(SAVL_Node* N) {
		SAVL_Node* Start;   // where the walk up begins

		if (N->left_child && N->right_child) {
			SAVL_Node* Su = N->right_child->Leftmost();   // in-order successor
			if (Su->parent != N) {
				Start = Su->parent;
				SetLeft(Su->parent, Su->right_child);      // unhook Su (it has no left child)
				SetRight(Su, N->right_child);
			}
			else {
				Start = Su;                                // Su is N's direct right child
			}
			Replace(N, Su);
			SetLeft(Su, N->left_child);
		}
		else {
			SAVL_Node* C = N->left_child ? N->left_child : N->right_child;
			Start = N->parent;
			Replace(N, C);
		}

		delete N;
		FixUp(Start);
	}

	void edit(SAVL_Node* N, const string& text, const string& author) {
		N->line_text = text;
		N->author = author;
	}

	SAVL_Node* successor(SAVL_Node* N) {
		if (N->right_child) return N->right_child->Leftmost();
		while (N->Pos == 'R') N = N->parent;
		return N->parent;
	}

	SAVL_Node* predecessor(SAVL_Node* N) {
		if (N->left_child) return N->left_child->Rightmost();
		while (N->Pos == 'L') N = N->parent;
		return N->parent;
	}

	void clear() { Destroy(Root); Root = 0; }

	static void Destroy(SAVL_Node* N) {
		if (!N) return;
		Destroy(N->left_child);
		Destroy(N->right_child);
		delete N;
	}

	static SAVL_Node* Copy(SAVL_Node* N, SAVL_Node* P) {
		if (!N) return 0;
		SAVL_Node* C = new SAVL_Node(N->lineID, N->line_text, N->author, P);
		C->height = N->height;
		C->subtree_size = N->subtree_size;
		C->Pos = N->Pos;
		C->left_child = Copy(N->left_child, C);
		C->right_child = Copy(N->right_child, C);
		return C;
	}
};