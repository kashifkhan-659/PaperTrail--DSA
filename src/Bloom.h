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

//The blocklist's filter: m counters of 4 bits (0 to 15) so words can be taken out again
const int blocklistCounters = 1024;
const int blocklistHashes = 3;
const int counterLimit = 15;

class CountingBloomFilter {
public:
    CountingBloomFilter(int counterTotal, int hashTotal);
    ~CountingBloomFilter();
    CountingBloomFilter(const CountingBloomFilter&) = delete;
    CountingBloomFilter& operator=(const CountingBloomFilter&) = delete;

    //A counter at 15 stays there: it no longer knows how many words share it
    void add(const std::string& item);
    void remove(const std::string& item);
    bool mightContain(const std::string& item) const;

    int saturatedCount() const;
    int counterAt(int position) const;
    //Tests only: a value that add and remove can never reach, for the checker's blocklist test
    void setCounter(int position, int value);
    int size() const;
    int hashCount() const;

private:
    unsigned char* counters;
    int total;
    int hashes;
};

#endif
