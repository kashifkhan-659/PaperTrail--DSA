#ifndef bloom_h
#define bloom_h

#include <string>
#include "Hashing.h"

//Every commit's filter: 4 KB of bits and three hashes
const int commitBloomBits = 32768;
const int commitBloomHashes = 3;

//A filter of m bits with k positions per item from double hashing; it can say yes wrongly but never no wrongly
class BloomFilter {
public:
    BloomFilter(int bitTotal, int hashTotal);
    BloomFilter(const BloomFilter& other);
    BloomFilter& operator=(const BloomFilter& other);
    ~BloomFilter();

    void add(const std::string& item);
    bool mightContain(const std::string& item) const;
    //Sets every bit that is set in other (both must have the same size)
    void orWith(const BloomFilter& other);

    bool bitAt(int position) const;
    int bitCount() const;
    int hashCount() const;
    int setBitCount() const;

private:
    unsigned char* bytes;
    int bits;
    int hashes;

    int byteCount() const;
    void setBit(unsigned long long position);
};

#endif
