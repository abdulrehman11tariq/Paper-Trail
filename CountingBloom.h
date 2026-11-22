#ifndef COUNTING_BLOOM_H
#define COUNTING_BLOOM_H

#include <cstdint>
#include <string>
#include "BloomFilter.h"      // for fnv1a and djb2(hashing funcs)

class CountingBloom {

    uint64_t NumCounters;         // m
    int PosPerWord;               // k
    uint64_t nBytes;
    unsigned char* counters;      // one byte per counter, value 0..15

    uint64_t position(uint32_t h1, uint32_t h2, int i) const {

        uint64_t  b =  ((uint64_t)h1 + (uint64_t)i * (uint64_t)h2) % NumCounters;

        return b;
    
    }

    int getCounter(uint64_t p) const {
        
        unsigned char b = data[p / 2];
        
        if (p % 2 == 0) return b % 16;
    
        return b / 16;
    
    }

    void setCounter(uint64_t p, int v) {
        
        unsigned char b = data[p / 2];
        int low = b % 16;
        
        int high = b / 16;
        
        if (p % 2 == 0) low = v;
        
        else high = v;
        
        data[p / 2] = (unsigned char)(high * 16 + low);
    }


public:

    CountingBloom(uint64_t m = 1024, int k = 3) {
    
        NumCounters = m;
         
        if (m == 0) {
            NumCounters = 1;
        }


        PosPerWord = k;
        if (PosPerWord <= 0) {
            PosPerWord = 1;

        }

        nBytes = (NumCounters + 1) / 2;          // 2 counters per byte

        counters = new unsigned char[NumCounters]();
    
    }

    ~CountingBloom() { 
        delete[] counters;
    }

    // deleting copy const and = operator 
    CountingBloom(const CountingBloom&) = delete;
    CountingBloom& operator=(const CountingBloom&) = delete;

    // increment the k counters, each saturating at 15
    void add(const std::string& word) {
        
        uint32_t h1 = fnv1a(word);
        uint32_t h2 = djb2(word) | 1u;
        
        for (int i = 0; i < PosPerWord; i++) {

            uint64_t p = position(h1, h2, i);
            int c = getCounter(p);
            if (c < 15) setCounter(p, c + 1);

        }

    }

    // decrement the k counters, but never one at 15 (it may have lost its true count)
    // and never below 0
    void remove(const std::string& word) {

        uint32_t h1 = fnv1a(word);
        uint32_t h2 = djb2(word) | 1u;
        
        for (int i = 0; i < PosPerWord; i++) {
        
            uint64_t p = position(h1, h2, i);
            int c = getCounter(p);

            if (c > 0 && c < 15) setCounter(p, c - 1);
        
        }
    
    }


    // false = definitely not in the filter; true = all k counters > 0 (ask the exact set)
    bool mightContain(const std::string& word) const {

        uint32_t h1 = fnv1a(word);
        uint32_t h2 = djb2(word) | 1u;

        for (int i = 0; i < PosPerWord; i++)
        {
            bool bo = getCounter(position(h1, h2, i));

        if (bo == 0)   return 0;

    }
        return true;
    }

    int saturatedCount() const {                 // for "fptest counting"
       
        int c = 0;
        
        for (uint64_t i = 0; i < NumCounters; i++) 
            if (getCounter(p) == 15) c++;
    
        return c;
    
    }

    int counterAt(uint64_t p) const { // for the invariant checker
        return getCounter(p);
    }   
    
    uint64_t counterCount() const {
        return NumCounters;
    }

    int hashCount() const { 
        return PosPerWord;
    }

};

#endif