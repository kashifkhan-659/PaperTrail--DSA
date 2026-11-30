#include "Hashing.h"

unsigned long long intHash(unsigned long long id) {
    return (id * 2654435761) & 0xFFFFFFFF;
}

unsigned long long fnv1a(const std::string& text) {
    unsigned long long hash = 2166136261;
    int length = (int)text.size();
    for (int i = 0; i < length; i++)
    {
        hash ^= (unsigned char)text[i];
        hash = (hash * 16777619) & 0xFFFFFFFF;
    }
    return hash;
}

unsigned long long djb2(const std::string& text) {
    unsigned long long hash = 5381;
    int length = (int)text.size();
    for (int i = 0; i < length; i++)
        hash = (hash * 33 + (unsigned char)text[i]) & 0xFFFFFFFF;
    return hash;
}

unsigned long long bloomPosition(unsigned long long h1, unsigned long long h2, int i, unsigned long long m) {
    return (h1 + i * h2) % m;
}

Lcg::Lcg(unsigned long long seed) : state(seed) {}

unsigned long long Lcg::next() {
    state = (state * 1103515245 + 12345) % 2147483648;
    return state;
}

//The low bits of a power-of-two LCG repeat quickly (the last one just alternates), so only the top 15 are used.
//Every limit the fuzzer asks for is far below 32768.
unsigned long long Lcg::below(unsigned long long limit) {
    return (next() >> 16) % limit;
}
