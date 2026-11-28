#ifndef RING_QUEUE_H
#define RING_QUEUE_H

template <typename T>

class RingQueue {
    T* buffer;
    int cap;
    int head;      // slot of the front item
    int size;

    void grow() {

        int newCap = cap * 2;
        T* nb = new T[newCap];
        
        for (int i = 0; i < size; i++)
            nb[i] = buffer[(head + i) % cap];     // front-to-back order
        
        delete[] buffer;
    
        buffer = nb;
        cap = newCap;
        head = 0;
    
    }

public:
    RingQueue() : buffer(new T[4]), cap(4), head(0), size(0) {
    }

    ~RingQueue() { 
        delete[] buffer;
    }

    RingQueue(const RingQueue&) = delete;
    RingQueue& operator=(const RingQueue&) = delete;

    void push(const T& v) {                        // enqueue at the back

        if (size == cap)   grow();
    
        buffer[(head + size) % cap] = v;
        size++;
    
    }

    T pop() {          
        // dequeue from the front; caller checks empty()
    
        T v = buffer[head];
        
        head = (head + 1) % cap;
        size--;
        return v;
    
    }

    T& get(int i) {             // i-th from the front
        return buffer[(head + i) % cap];
    }               
    
    const T& get(int i) const { 
        return buffer[(head + i) % cap];
    }

    int getSize() const {
        return size;
    }

    bool empty() const { 
        return size == 0;
    }
    
    int capacity() const { 
        return cap;
    }     

    void clear() { 
        head = 0;
        size = 0;
    }

};

#endif