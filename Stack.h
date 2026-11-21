#pragma once
#include <iostream>
using namespace std;

class MyIntDynamicArray {

public:

	int* arr;
	int capacity;

	MyIntDynamicArray(int cap) {
		if (cap < 1) cap = 1;
		this->capacity = cap;
		arr = new int[this->capacity];
	}

	// allocate a bigger array, copy the old items over, free the old one
	void resize(int newCapacity) {
		int* newArr = new int[newCapacity];
		for (int i = 0; i < capacity; i++) {
			newArr[i] = arr[i];
		}
		delete[] arr;
		arr = newArr;
		capacity = newCapacity;
	}

	~MyIntDynamicArray() {
		delete[] arr;
		arr = nullptr;
	}
};

class MyStack {

private:

	int size;
	MyIntDynamicArray data;

public:

	MyStack(int cap) : data(cap) {
		size = 0;
	}

	void push(int ID) {

		if (size == data.capacity) { data.resize(data.capacity * 2); }   // grow when full

		data.arr[size] = ID;   // top of the stack is at index size-1
		size++;
	}

	void pop() {

		if (size == 0) { return; }

		size--;
	}

	// returns -1 if the stack is empty (IDs start at 1, so -1 is never a real ID)
	int peek() {

		if (size == 0) { return -1; }

		return data.arr[size - 1];
	}

	bool isEmpty() { return size == 0; }

	int getSize() { return size; }

};