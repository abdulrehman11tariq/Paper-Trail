#pragma once
#include <iostream>
using namespace std;

struct myPair {

	int fileA;
	int fileB;
	int visit;
	double score;

};

class MyDynamicArray {

public:

	myPair* arr;
	int capacity;

	MyDynamicArray(int cap) {

		if (cap < 1) cap = 1;
		this->capacity = cap;
		arr = new myPair[this->capacity];

	}

	// allocate a bigger array, copy the old items over, free the old one
	void resize(int newCapacity) {

		myPair* newArr = new myPair[newCapacity];

		for (int i = 0; i < capacity; i++) {
			newArr[i] = arr[i];
		}

		delete[] arr;
		arr = newArr;
		capacity = newCapacity;

	}

	~MyDynamicArray() {

		delete[] arr;
		arr = nullptr;
	}

};

// smaller score is smaller, on equal scores the later visit is smaller
bool isSmaller(const myPair& a, const myPair& b) {

	if (a.score != b.score)
		return a.score < b.score;


	return a.visit > b.visit;

}

class MinHeap {

private:

	int size;
	MyDynamicArray data;

public:

	MinHeap(int cap) : data(cap) {
		size = 0;
	}

	int getSize() { return size; }

	myPair getMinimum() { return data.arr[0]; }

	void deleteValue() {

		if (size == 0) { return; }

		myPair* arr = data.arr;

		// we get the rightmost node, delete it, and its value goes to the root
		size--;
		myPair val = arr[size];
		arr[0] = val;

		// now we start percolating down

		int i = 0;
		while (2 * i + 1 < size) {

			int smallchild = 2 * i + 1;                                                  // left child

			if (smallchild + 1 < size && isSmaller(arr[smallchild + 1], arr[smallchild])) { // right child exists and is smaller
				smallchild++;
			}

			if (isSmaller(arr[smallchild], arr[i])) {
				myPair t = arr[smallchild];
				arr[smallchild] = arr[i];
				arr[i] = t;
				i = smallchild;
			}
			else {
				break;
			}
		}

	}

	void insert(myPair y) {

		if (size == data.capacity) { data.resize(data.capacity * 2); }   // grow instead of rejecting

		myPair* arr = data.arr;   // read after resize, the pointer may have changed

		arr[size] = y;
		size++;

		// start percolating up

		int i = size - 1;

		while (i > 0 && isSmaller(arr[i], arr[(i - 1) / 2])) {

			myPair t = arr[i];
			arr[i] = arr[(i - 1) / 2];
			arr[(i - 1) / 2] = t;
			i = (i - 1) / 2;
		}

	}

};