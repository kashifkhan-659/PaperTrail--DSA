#ifndef similarity_h
#define similarity_h

#include "Engine.h"

//Scores are fractions; two are compared by cross multiplication so no floats are needed
struct SimilarPair {
    long long num = 0;
    long long den = 1;
    long long exactNum = 0;
    long long exactDen = 1;
    long long visit = 0;
    unsigned long long a = 0;
    unsigned long long b = 0;
};

//The similar command: the k most alike pairs of live documents by shingle containment, Bloom estimate beside the exact value
class Similarity {
public:
    static void run(Engine& engine, int k, int threshold);
};

#endif
