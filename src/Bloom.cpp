#include "Bloom.h"

BloomFilter::BloomFilter(int bitTotal, int hashTotal) : bytes(nullptr), bits(bitTotal), hashes(hashTotal) {
    bytes = new unsigned char[byteCount()]();
}

BloomFilter::BloomFilter(const BloomFilter& other) : bytes(nullptr), bits(other.bits), hashes(other.hashes) {
    bytes = new unsigned char[byteCount()];
    for (int i = 0; i < byteCount(); i++)
        bytes[i] = other.bytes[i];
}

BloomFilter& BloomFilter::operator=(const BloomFilter& other) {
    if (this == &other)
        return *this;
    unsigned char* copy = new unsigned char[other.byteCount()];
    for (int i = 0; i < other.byteCount(); i++)
        copy[i] = other.bytes[i];
    delete[] bytes;
    bytes = copy;
    bits = other.bits;
    hashes = other.hashes;
    return *this;
}

BloomFilter::~BloomFilter() {
    delete[] bytes;
}

int BloomFilter::byteCount() const {
    return (bits + 7) / 8;
}

void BloomFilter::setBit(unsigned long long position) {
    bytes[position / 8] |= (unsigned char)(1 << (position % 8));
}

void BloomFilter::add(const std::string& item) {
    unsigned long long h1 = fnv1a(item);
    unsigned long long h2 = djb2(item) | 1;
    for (int i = 0; i < hashes; i++)
        setBit(bloomPosition(h1, h2, i, bits));
}

bool BloomFilter::mightContain(const std::string& item) const {
    unsigned long long h1 = fnv1a(item);
    unsigned long long h2 = djb2(item) | 1;
    for (int i = 0; i < hashes; i++)
    {
        if (!bitAt((int)bloomPosition(h1, h2, i, bits)))
            return false;
    }
    return true;
}

void BloomFilter::orWith(const BloomFilter& other) {
    for (int i = 0; i < byteCount() && i < other.byteCount(); i++)
        bytes[i] |= other.bytes[i];
}

bool BloomFilter::bitAt(int position) const {
    return (bytes[position / 8] >> (position % 8)) & 1;
}

int BloomFilter::bitCount() const {
    return bits;
}

int BloomFilter::hashCount() const {
    return hashes;
}

int BloomFilter::setBitCount() const {
    int total = 0;
    for (int i = 0; i < bits; i++)
    {
        if (bitAt(i))
            total++;
    }
    return total;
}

CountingBloomFilter::CountingBloomFilter(int counterTotal, int hashTotal)
    : counters(nullptr), total(counterTotal), hashes(hashTotal) {
    counters = new unsigned char[total]();
}

CountingBloomFilter::~CountingBloomFilter() {
    delete[] counters;
}

void CountingBloomFilter::add(const std::string& item) {
    unsigned long long h1 = fnv1a(item);
    unsigned long long h2 = djb2(item) | 1;
    for (int i = 0; i < hashes; i++)
    {
        unsigned long long position = bloomPosition(h1, h2, i, total);
        if (counters[position] < counterLimit)
            counters[position]++;
    }
}

void CountingBloomFilter::remove(const std::string& item) {
    unsigned long long h1 = fnv1a(item);
    unsigned long long h2 = djb2(item) | 1;
    for (int i = 0; i < hashes; i++)
    {
        unsigned long long position = bloomPosition(h1, h2, i, total);
        if (counters[position] > 0 && counters[position] < counterLimit)
            counters[position]--;
    }
}

bool CountingBloomFilter::mightContain(const std::string& item) const {
    unsigned long long h1 = fnv1a(item);
    unsigned long long h2 = djb2(item) | 1;
    for (int i = 0; i < hashes; i++)
    {
        if (counters[bloomPosition(h1, h2, i, total)] == 0)
            return false;
    }
    return true;
}

int CountingBloomFilter::saturatedCount() const {
    int saturated = 0;
    for (int i = 0; i < total; i++)
    {
        if (counters[i] == counterLimit)
            saturated++;
    }
    return saturated;
}

int CountingBloomFilter::counterAt(int position) const {
    return counters[position];
}

void CountingBloomFilter::setCounter(int position, int value) {
    counters[position] = (unsigned char)value;
}

int CountingBloomFilter::size() const {
    return total;
}

int CountingBloomFilter::hashCount() const {
    return hashes;
}
