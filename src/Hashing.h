#ifndef hashing_h
#define hashing_h

#include <string>

//Every hash is kept in 32 bits so all platforms agree
unsigned long long intHash(unsigned long long id);
unsigned long long fnv1a(const std::string& text);
unsigned long long djb2(const std::string& text);
unsigned long long bloomPosition(unsigned long long h1, unsigned long long h2, int i, unsigned long long m);

//The fuzzer's generator: state = (state * 1103515245 + 12345) mod 2^31
class Lcg {
public:
    Lcg(unsigned long long seed);
    unsigned long long next();
    unsigned long long below(unsigned long long limit);

private:
    unsigned long long state;
};

#endif
