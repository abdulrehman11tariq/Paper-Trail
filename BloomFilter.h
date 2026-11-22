#ifndef BLOOM_H
#define BLOOM_H


#include <cstdint>
#include <string>

uint32_t fnv1a(const std::string& s){
	uint32_t h = 2166136261u;   

	    for (unsigned char c : s) { 
        
            h ^= c;
            h *= 16777619u;
        
        }
	
        return h;

}


uint32_t djb2(const std::string& s){
	uint32_t h = 5381;
	   
    for (unsigned char c : s)
            h = h * 33 + c;
	        
        return h;

}


uint32_t hashInt(uint64_t id){
	uint32_t bucket = (id * 2654435761ULL);

    return bucket;

}

class BloomFilter {
    
    uint64_t NumBits;               // number of bits
    int PosPerToken;                    // positions per token
    uint64_t nBytes;          // size of data in bytes = ceil(m_/8)
    unsigned char* data;      // the bit array: 8 flags per byte



    uint64_t position(uint32_t h1, uint32_t h2, int i) const { // (h1 + i*h2) mod m, in 64-bit arithmetic

        uint64_t alpha =  (static_cast<uint64_t>(h1) + static_cast<uint64_t>(i) * static_cast<uint64_t>(h2)) % NumBits;
    
        return alpha;

    }
    

    bool getBit(uint64_t p) const {        // read bit p
        bool foo = (data[p / 8] >> (p % 8)) & 1;

        return foo;



    }


    void setBit(uint64_t p) {            // set bit p to 1

        data[p / 8] |= (unsigned char)(1u << (p % 8));

    }

public:
    
    BloomFilter(uint64_t m, int k) {  // m bits, k hashes, all bits start at 0

        NumBits = m;
		
        if (NumBits == 0) {
			NumBits = 1;
		}

		PosPerToken = k;

        if (PosPerToken <= 0) {
            PosPerToken = 1;
        }


		nBytes = (NumBits + 7) / 8;  // round up to nearest byte

		data = new unsigned char[nBytes]();



    }
    
    
    ~BloomFilter() {
        delete[] data;
    }

    
    BloomFilter(const BloomFilter&) = delete;
    
    BloomFilter& operator=(const BloomFilter&) = delete;

    void add(const std::string& token)          // computes k positions, sets those bits
    {

        uint32_t h1 = fnv1a(token);
        uint32_t h2 = djb2(token) | 1u;        //|1 is condition given in pdf

        for (int i = 0; i < PosPerToken ; i++) 

            setBit(position(h1, h2, i));
   
    }
   
    
    bool mightContain(const std::string& token) const    // false = definitely absent (some bit is 0)    // true  = probably present
    {

        uint32_t h1 = fnv1a(token);
        uint32_t h2 = djb2(token) | 1u;

        for (int i = 0; i < PosPerToken; i++) {

            uint64_t p = position(h1, h2, i);

            if (!getBit(p)) return false;


        }


        return true;

    }



    void copyFrom(const BloomFilter& other)     // new commit starts from its parent's bits
    {
        if (other.NumBits != NumBits) return;

        for (uint64_t i = 0; i < nBytes; i++) 
            
            data[i] = other.data[i];


    }


    void orWith(const BloomFilter& other)        // merge commit: bitwise OR of both parents
    {

        if (other.NumBits != NumBits) return;
        for (uint64_t i = 0; i < nBytes; i++) data[i] |= other.data[i];

    }

	uint64_t bitCount() const{
		return NumBits;
    }

    int hashCount() const{
        return PosPerToken;

    }

};


#endif