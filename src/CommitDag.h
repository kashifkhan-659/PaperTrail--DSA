#ifndef commitdag_h
#define commitdag_h

#include "RingQueue.h"
#include "Operation.h"
#include "Bloom.h"
#include "HashMap.h"
#include "Stack.h"

struct Commit {
    Commit(unsigned long long commitId, long long createdAt);
    Commit(unsigned long long commitId, long long createdAt, const BloomFilter& startFilter);
    Commit(const Commit&) = delete;
    Commit& operator=(const Commit&) = delete;

    unsigned long long id;
    Commit* parent1;
    Commit* parent2;          //Only merge commits
    long long tick;
    int depth;                //Root 0, else 1 + larger parent depth
    RingQueue<Op> ops;        //Immutable after creation, read with get(i)
    BloomFilter filter;
    int refCount;             //Child commits + document heads
    unsigned int stampA;      //Per-traversal stamps for LCA
    unsigned int stampB;
};

//Owns every commit. A commit lives while a child commit or a document head points at it.
class CommitDag {
public:
    CommitDag();
    ~CommitDag();
    CommitDag(const CommitDag&) = delete;
    CommitDag& operator=(const CommitDag&) = delete;

    Commit* createRoot(long long tick);
    //The filter starts as a copy of the parent's and gets the tokens of every inserted and edited text
    Commit* createCommit(Commit* parent, const RingQueue<Op>& ops, long long tick);
    //Same, plus a second parent whose filter is ORed in; depth is 1 + the larger parent depth
    Commit* createMerge(Commit* parent1, Commit* parent2, const RingQueue<Op>& ops, long long tick);

    void addRef(Commit* commit);
    //At 0 the commit is freed and its parents lose one reference each, cascading
    void release(Commit* commit);

    //Deepest commit reachable from both heads, ties -> lowest id; nullptr when there is none.
    //The ahead lists get the commits reachable from one head only, in no particular order.
    Commit* lowestCommonAncestor(Commit* a, Commit* b, DynamicArray<Commit*>& aheadA,
                                 DynamicArray<Commit*>& aheadB);
    //True when x is head or can be reached from it through any parent
    bool isAncestor(Commit* x, Commit* head);

    Commit* find(unsigned long long id) const;
    int commitCount() const;

    unsigned long long nextCommitId;

private:
    HashMap<unsigned long long, Commit*> commits;
    unsigned int traversal;   //A fresh number per traversal, so old stamps never need clearing

    Commit* remember(Commit* commit);
    void stampAncestors(Commit* head, bool sideA, DynamicArray<Commit*>& visited);
};

#endif
